#include "engine/MonitorLink.h"
#include <cmath>

namespace ts9
{
namespace
{
    double besselI0 (double x)
    {
        double sum = 1.0, term = 1.0;

        for (int k = 1; k < 40; ++k)
        {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
        }

        return sum;
    }
}

MonitorLink::MonitorLink()
{
    for (auto& b : buffer)
        b.assign ((size_t) capacity, 0.0f);

    prepare (48000.0, 48000.0);
}

void MonitorLink::prepare (double sourceSampleRate, double sinkSampleRate)
{
    sourceRate.store (juce::jmax (1.0, sourceSampleRate));
    sinkRate = juce::jmax (1.0, sinkSampleRate);
    nominalStep = sourceRate.load() / sinkRate;

    // A Kaiser-windowed sinc for every fraction of a sample. Going down in rate, the cutoff follows the lower rate.
    constexpr double beta = 7.0;
    const double cutoff = 0.94 * juce::jmin (1.0, 1.0 / nominalStep);
    table.assign ((size_t) ((phases + 1) * taps), 0.0f);

    for (int p = 0; p <= phases; ++p)
    {
        const double fraction = (double) p / phases;
        double sum = 0.0;
        double h[taps];

        for (int i = 0; i < taps; ++i)
        {
            const double x = (double) (i - (half - 1)) - fraction;     // distance from the position that is read
            const double w = x / half;
            const double window = std::abs (w) >= 1.0 ? 0.0 : besselI0 (beta * std::sqrt (1.0 - w * w)) / besselI0 (beta);
            const double a = juce::MathConstants<double>::pi * cutoff * x;
            h[i] = window * (std::abs (a) < 1.0e-9 ? 1.0 : std::sin (a) / a);
            sum += h[i];
        }

        for (int i = 0; i < taps; ++i)
            table[(size_t) (p * taps + i)] = (float) (h[i] / sum);     // the level is exactly the same for every fraction
    }

    fadeStep = (float) (1.0 / juce::jmax (1.0, 0.005 * sinkRate));
    tailDecay = (float) std::exp (-1.0 / juce::jmax (1.0, 0.005 * sinkRate));
    last[0] = last[1] = tail[0] = tail[1] = 0.0f;
    margin = baseMargin;
    largestPull = 0;
    largestPush.store (0);
    underruns.store (0);
    latencyMs.store (0.0);
    correctionPpm.store (0.0);
    playing = false;
    flush = true;
}

void MonitorLink::push (const float* left, const float* right, int numSamples, double now) noexcept
{
    if (numSamples <= 0 || numSamples > capacity)
        return;

    const auto w = written.load (std::memory_order_relaxed);

    if (w + numSamples - released.load (std::memory_order_acquire) > capacity)
        return;   // nobody pulls

    const int start = (int) (w & (capacity - 1));
    const int first = juce::jmin (numSamples, capacity - start);
    const float* source[2] = { left, right };

    for (int c = 0; c < 2; ++c)
    {
        std::copy (source[c], source[c] + first, buffer[c].begin() + start);
        std::copy (source[c] + first, source[c] + numSamples, buffer[c].begin());
    }

    if (numSamples > largestPush.load (std::memory_order_relaxed))
        largestPush.store (numSamples, std::memory_order_relaxed);

    arrival.store ((double) (w + numSamples) - now * sourceRate.load (std::memory_order_relaxed), std::memory_order_relaxed);
    written.store (w + numSamples, std::memory_order_release);
}

void MonitorLink::addTail (float* left, float* right, int from, int to) noexcept
{
    if (std::abs (tail[0]) + std::abs (tail[1]) < 1.0e-6f)
        return;

    for (int i = from; i < to; ++i)
    {
        tail[0] *= tailDecay;
        tail[1] *= tailDecay;
        left[i] += tail[0];
        right[i] += tail[1];
    }
}

void MonitorLink::restart (juce::int64 writtenNow) noexcept
{
    for (int c = 0; c < 2; ++c)
    {
        tail[c] += last[c];
        last[c] = 0.0f;
    }

    playing = false;
    flush = false;
    firstValid = writtenNow;
    smoothedError = 0.0;
    fade = 0.0f;
    released.store (writtenNow, std::memory_order_release);
    latencyMs.store (0.0, std::memory_order_relaxed);
}

void MonitorLink::pull (float* left, float* right, int numSamples, double now) noexcept
{
    juce::FloatVectorOperations::clear (left, numSamples);
    juce::FloatVectorOperations::clear (right, numSamples);

    const auto available = written.load (std::memory_order_acquire);

    if (flush)
        restart (available);   // what is in the buffer is old

    largestPull = juce::jmax (largestPull, numSamples);

    const double rate = sourceRate.load (std::memory_order_relaxed);
    const int block = largestPush.load (std::memory_order_relaxed);
    const double onItsWay = arrival.load (std::memory_order_relaxed) + now * rate - (double) available;
    const bool sourceRunning = block > 0 && onItsWay < 4.0 * block + 0.05 * rate;
    const double arrived = (double) available + juce::jlimit (0.0, (double) block, onItsWay);

    // Enough to be safe just before the next block arrives, whatever the order of the two callbacks, plus a margin.
    const double target = block + largestPull * nominalStep + half + margin * rate;

    if (! playing)
    {
        const double position = arrived - target;
        const auto index = (juce::int64) std::floor (position);

        if (! sourceRunning || index - half < firstValid)
        {
            addTail (left, right, 0, numSamples);
            return;
        }

        playing = true;
        readIndex = index;
        readFraction = position - (double) index;
    }

    const double error = arrived - ((double) readIndex + readFraction) - target;

    if (std::abs (error) > 0.25 * rate)   // far off (one of the devices stood still): start again
    {
        restart (available);
        addTail (left, right, 0, numSamples);
        return;
    }

    // A slow control loop: the error is averaged over about a second and removed over about ten.
    const double elapsed = numSamples / sinkRate;
    smoothedError += (error - smoothedError) * (1.0 - std::exp (-elapsed));
    const double correction = juce::jlimit (-maxCorrection, maxCorrection, smoothedError / (10.0 * rate));
    const double step = nominalStep * (1.0 + correction);

    correctionPpm.store (correction * 1.0e6, std::memory_order_relaxed);
    latencyMs.store (1000.0 * target / rate, std::memory_order_relaxed);

    // How many samples can be made from what has arrived? Fewer than asked for: the sound dies away, then
    // it starts again.
    const double room = (double) (available - half - 1 - readIndex) - readFraction;
    const int count = room < 0.0 ? 0 : (int) juce::jmin ((double) numSamples, std::floor (room / step) + 1.0);
    const bool ranEmpty = count < numSamples;

    for (int i = 0; i < count; ++i)
    {
        const double phase = readFraction * phases;
        const int p = juce::jmin (phases - 1, (int) phase);
        const float t = (float) (phase - p);
        const float* h0 = table.data() + p * taps;
        const float* h1 = h0 + taps;
        const auto base = readIndex - (half - 1);
        float sumL = 0.0f, sumR = 0.0f;

        for (int k = 0; k < taps; ++k)
        {
            const float h = h0[k] + t * (h1[k] - h0[k]);
            const auto at = (size_t) ((base + k) & (capacity - 1));
            sumL += h * buffer[0][at];
            sumR += h * buffer[1][at];
        }

        fade = juce::jmin (1.0f, fade + fadeStep);
        left[i] = sumL * fade;
        right[i] = sumR * fade;

        readFraction += step;
        const auto whole = (juce::int64) readFraction;
        readIndex += whole;
        readFraction -= (double) whole;
    }

    if (count > 0)
    {
        last[0] = left[count - 1];
        last[1] = right[count - 1];
    }

    addTail (left, right, 0, count);   // of an earlier stop, if it is still there

    if (ranEmpty)
    {
        if (sourceRunning)   // not because the source stopped: these devices need a little more in the buffer
        {
            underruns.fetch_add (1, std::memory_order_relaxed);
            margin = juce::jmin (maxMargin, margin + marginStep);
        }

        restart (available);
        addTail (left, right, count, numSamples);
        return;
    }

    released.store (readIndex - half, std::memory_order_release);
}
} // namespace ts9
