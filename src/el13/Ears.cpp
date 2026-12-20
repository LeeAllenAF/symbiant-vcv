#include "Ears.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>

namespace el13 {

const Band kBands[kNumBands] = { { "sub", 20, 60 },          { "bass", 60, 150 },         { "low-mid", 150, 400 },       { "mid", 400, 1000 },
                                 { "upper-mid", 1000, 2500 }, { "presence", 2500, 6000 }, { "brilliance", 6000, 12000 }, { "air", 12000, 20000 } };

namespace {

const double kPi = 3.14159265358979323846;
const double kFloor = -120.0;

double power(double p) { return p > 1.0e-12 ? 10.0 * std::log10(p) : kFloor; }
double level(double a) { return power(a * a); }

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    double operator()(double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// The two filters of ITU-R BS.1770: the head's lift of the highs, and the ear's loss of the lows.
Biquad headFilter(double rate)
{
    const double k = std::tan(kPi * 1681.974450955533 / rate), q = 0.7071752369554196, vh = std::pow(10.0, 3.999843853973347 / 20.0), vb = std::pow(vh, 0.4996667741545416);
    const double a0 = 1.0 + k / q + k * k;
    Biquad f;
    f.b0 = (vh + vb * k / q + k * k) / a0;
    f.b1 = 2.0 * (k * k - vh) / a0;
    f.b2 = (vh - vb * k / q + k * k) / a0;
    f.a1 = 2.0 * (k * k - 1.0) / a0;
    f.a2 = (1.0 - k / q + k * k) / a0;
    return f;
}

Biquad earFilter(double rate)
{
    const double k = std::tan(kPi * 38.13547087602444 / rate), q = 0.5003270373238773, a0 = 1.0 + k / q + k * k;
    Biquad f;
    f.b0 = 1.0;
    f.b1 = -2.0;
    f.b2 = 1.0;
    f.a1 = 2.0 * (k * k - 1.0) / a0;
    f.a2 = (1.0 - k / q + k * k) / a0;
    return f;
}

Biquad lowPass(double hz, double rate)
{
    const double k = std::tan(kPi * hz / rate), q = std::sqrt(0.5), a0 = 1.0 + k / q + k * k;
    Biquad f;
    f.b0 = f.b2 = k * k / a0;
    f.b1 = 2.0 * f.b0;
    f.a1 = 2.0 * (k * k - 1.0) / a0;
    f.a2 = (1.0 - k / q + k * k) / a0;
    return f;
}

void fft(std::vector<std::complex<double>>& x) // in place; the size is a power of two
{
    const std::size_t n = x.size();
    for (std::size_t i = 1, j = 0; i < n; ++i)
    {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(x[i], x[j]);
    }
    for (std::size_t length = 2; length <= n; length <<= 1)
    {
        std::vector<std::complex<double>> turn(length / 2);
        for (std::size_t k = 0; k < turn.size(); ++k)
            turn[k] = std::polar(1.0, -2.0 * kPi * static_cast<double>(k) / static_cast<double>(length));
        for (std::size_t i = 0; i < n; i += length)
            for (std::size_t k = 0; k < length / 2; ++k)
            {
                const std::complex<double> a = x[i + k], b = x[i + k + length / 2] * turn[k];
                x[i + k] = a + b;
                x[i + k + length / 2] = a - b;
            }
    }
}

double lufs(double energy) { return energy > 1.0e-12 ? -0.691 + 10.0 * std::log10(energy) : kFloor; }

// The highest point between the samples too, looked for where it can be: near the loudest samples.
double truePeakOf(const std::vector<float>& x, double samplePeak)
{
    const int reach = 16;
    double highest = samplePeak;
    static const std::vector<double> table = [] {
        std::vector<double> t;
        for (int phase = 1; phase < 4; ++phase)
            for (int k = -reach + 1; k <= reach; ++k)
            {
                const double d = k - phase / 4.0;
                t.push_back(std::sin(kPi * d) / (kPi * d) * (0.5 + 0.5 * std::cos(kPi * d / (reach + 1))));
            }
        return t;
    }();
    for (std::size_t i = reach; i + reach < x.size(); ++i)
        if (std::max(std::abs(x[i]), std::abs(x[i + 1])) > 0.6 * samplePeak)
            for (int phase = 0; phase < 3; ++phase)
            {
                double sum = 0.0;
                for (int k = 0; k < 2 * reach; ++k)
                    sum += table[phase * 2 * reach + k] * x[i - reach + 1 + k];
                highest = std::max(highest, std::abs(sum));
            }
    return highest;
}

// The note of a single voice, by YIN: how far the sound has to be moved to fall on itself again.
void findPitch(const Sound& s, Heard& h)
{
    const int every = std::max(1, static_cast<int>(std::lround(s.sampleRate / 12000.0)));
    const double rate = s.sampleRate / every;
    Biquad a = lowPass(2500.0, s.sampleRate), b = lowPass(2500.0, s.sampleRate);
    std::vector<double> x;
    double energy = 0.0;
    for (std::size_t i = 0; i < s.left.size(); ++i)
    {
        const double y = b(a(0.5 * (s.left[i] + s.right[i])));
        if (i % every == 0)
        {
            x.push_back(y);
            energy += y * y;
        }
    }
    const int longest = static_cast<int>(rate / 28.0), window = 2 * longest, shortest = static_cast<int>(rate / 2000.0);
    if (static_cast<int>(x.size()) < window + longest + 2)
        return;
    energy /= static_cast<double>(x.size());
    const int moments = std::min<int>(30, 1 + static_cast<int>(x.size() - window - longest - 2) / (window / 2));
    std::vector<double> found;
    int used = 0;
    for (int m = 0; m < moments; ++m)
    {
        const std::size_t from = moments > 1 ? (x.size() - window - longest - 2) * m / (moments - 1) : 0;
        double own = 0.0;
        for (int i = 0; i < window; ++i)
            own += x[from + i] * x[from + i];
        if (own / window < 0.1 * energy)
            continue; // a rest
        ++used;
        std::vector<double> d(longest + 2, 1.0);
        double sum = 0.0;
        for (int lag = 1; lag < longest + 2; ++lag)
        {
            double apart = 0.0;
            for (int i = 0; i < window; ++i)
            {
                const double e = x[from + i] - x[from + i + lag];
                apart += e * e;
            }
            sum += apart;
            d[lag] = sum > 0.0 ? apart * lag / sum : 1.0;
        }
        for (int lag = std::max(2, shortest); lag <= longest; ++lag)
            if (d[lag] < 0.12 && d[lag] <= d[lag + 1])
            {
                const double left = d[lag - 1], mid = d[lag], right = d[lag + 1], bend = left - 2.0 * mid + right;
                found.push_back(rate / (lag + (bend > 0.0 ? 0.5 * (left - right) / bend : 0.0)));
                break;
            }
    }
    std::size_t most = 0;
    for (const double hz : found)
    {
        std::size_t count = 0;
        double sum = 0.0;
        for (const double other : found)
            if (std::abs(1200.0 * std::log2(other / hz)) < 50.0)
            {
                ++count;
                sum += other;
            }
        if (count > most)
        {
            most = count;
            h.pitch = sum / static_cast<double>(count);
        }
    }
    h.pitchShare = used ? static_cast<double>(most) / used : 0.0;
    if (h.pitchShare < 0.4)
        h.pitch = 0.0;
}

std::string said(const char* format, double value)
{
    char text[200];
    std::snprintf(text, sizeof text, format, value);
    return text;
}

} // namespace

void Memory::prepare(double sampleRate)
{
    auto fresh = std::make_shared<Tape>();
    fresh->sampleRate = sampleRate;
    const std::size_t size = static_cast<std::size_t>(sampleRate * kSeconds);
    fresh->left.assign(size, 0.0f);
    fresh->right.assign(size, 0.0f);
    std::lock_guard<std::mutex> lock(mutex_);
    tape_ = fresh; // one that is being recalled lives until that is done
    playing_ = fresh.get();
}

std::shared_ptr<Memory::Tape> Memory::tape() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return tape_;
}

double Memory::remembered() const
{
    const auto t = tape();
    return t ? std::min<double>(static_cast<double>(t->heard.load(std::memory_order_acquire)) / t->sampleRate, kSeconds) : 0.0;
}

double Memory::clock() const
{
    const auto t = tape();
    return t ? static_cast<double>(t->heard.load(std::memory_order_acquire)) / t->sampleRate : 0.0;
}

Sound Memory::recall(double seconds, double ago) const
{
    Sound s;
    const auto t = tape();
    if (!t)
        return s;
    s.sampleRate = t->sampleRate;
    const std::uint64_t now = t->heard.load(std::memory_order_acquire), size = t->left.size();
    // Keeps away from the oldest half second, which is being written over meanwhile.
    const std::uint64_t oldest = now > size ? now - size + static_cast<std::uint64_t>(0.5 * t->sampleRate) : 0;
    const std::uint64_t back = static_cast<std::uint64_t>(std::max(0.0, ago) * t->sampleRate), length = static_cast<std::uint64_t>(std::max(0.0, seconds) * t->sampleRate);
    const std::uint64_t end = now > back ? std::max(now - back, oldest) : oldest, from = std::max(oldest, end > length ? end - length : 0);
    for (std::uint64_t i = from; i < end; ++i)
    {
        s.left.push_back(t->left[i % size]);
        s.right.push_back(t->right[i % size]);
    }
    return s;
}

Heard measure(const Sound& s)
{
    Heard h;
    std::fill(h.bands, h.bands + kNumBands, kFloor);
    std::fill(h.share, h.share + kNumBands, 0.0);
    const std::size_t n = s.left.size();
    h.seconds = s.seconds();
    if (n == 0)
        return h;
    const std::vector<float>* const sides[2] = { &s.left, &s.right };

    double steady[2], peak[2] = {}, energy[2] = {}, across = 0.0, together = 0.0;
    for (int c = 0; c < 2; ++c)
    {
        double sum = 0.0;
        for (const float v : *sides[c])
            sum += v;
        steady[c] = sum / static_cast<double>(n);
        h.steadyVolts[c] = 10.0 * steady[c];
    }
    Biquad lows[2] = { lowPass(150.0, s.sampleRate), lowPass(150.0, s.sampleRate) };
    double lowEnergy[2] = {}, lowAcross = 0.0;
    Biquad head[2] = { headFilter(s.sampleRate), headFilter(s.sampleRate) }, ear[2] = { earFilter(s.sampleRate), earFilter(s.sampleRate) };
    const std::size_t hop = static_cast<std::size_t>(0.1 * s.sampleRate);
    std::vector<double> tenths; // the weighted energy of each tenth of a second, both sides added
    double weighted = 0.0, allWeighted = 0.0;
    for (std::size_t i = 0; i < n; ++i)
    {
        double x[2], low[2];
        for (int c = 0; c < 2; ++c)
        {
            const double raw = (*sides[c])[i];
            peak[c] = std::max(peak[c], std::abs(raw));
            h.clipped += std::abs(raw) >= 0.9999 ? 1 : 0;
            x[c] = raw - steady[c];
            energy[c] += x[c] * x[c];
            low[c] = lows[c](x[c]);
            lowEnergy[c] += low[c] * low[c];
            const double y = ear[c](head[c](x[c]));
            weighted += y * y;
        }
        across += x[0] * x[1];
        lowAcross += low[0] * low[1];
        together += 0.25 * (x[0] + x[1]) * (x[0] + x[1]);
        if ((i + 1) % hop == 0)
        {
            tenths.push_back(weighted / static_cast<double>(hop));
            allWeighted += weighted;
            weighted = 0.0;
        }
    }
    allWeighted += weighted;

    double highest = 0.0;
    for (int c = 0; c < 2; ++c)
    {
        h.rms[c] = power(energy[c] / n);
        h.peak[c] = level(peak[c]);
        highest = std::max(highest, peak[c]);
    }
    h.isSilent = std::max(h.rms[0], h.rms[1]) < -70.0;
    if (h.isSilent)
        return h;
    h.truePeak = level(std::max(truePeakOf(s.left, highest), truePeakOf(s.right, highest)));
    const int louder = h.rms[0] >= h.rms[1] ? 0 : 1;
    h.crest = h.peak[louder] - h.rms[louder];
    h.correlation = energy[0] > 0.0 && energy[1] > 0.0 ? across / std::sqrt(energy[0] * energy[1]) : 0.0;
    if (power((lowEnergy[0] + lowEnergy[1]) / n) > -60.0)
        h.lowCorrelation = lowEnergy[0] > 0.0 && lowEnergy[1] > 0.0 ? lowAcross / std::sqrt(lowEnergy[0] * lowEnergy[1]) : 0.0;
    h.monoLoss = power(0.5 * (energy[0] + energy[1]) / n) - power(together / n);

    const auto mean = [&tenths](std::size_t from, std::size_t count) {
        double sum = 0.0;
        for (std::size_t i = from; i < from + count; ++i)
            sum += tenths[i];
        return sum / static_cast<double>(count);
    };
    if (tenths.size() < 4)
        h.loudness = h.loudest = lufs(allWeighted / n);
    else
    {
        std::vector<double> blocks;
        for (std::size_t i = 0; i + 4 <= tenths.size(); ++i)
            blocks.push_back(mean(i, 4));
        const auto gated = [&blocks](double gate) {
            double sum = 0.0;
            int count = 0;
            for (const double b : blocks)
                if (lufs(b) > gate)
                {
                    sum += b;
                    ++count;
                }
            return count ? sum / count : 0.0;
        };
        h.loudness = lufs(gated(std::max(-70.0, lufs(gated(-70.0)) - 10.0)));
        const std::size_t length = std::min<std::size_t>(30, tenths.size());
        for (std::size_t i = 0; i + length <= tenths.size(); ++i)
            if (lufs(mean(i, length)) > h.loudest)
            {
                h.loudest = lufs(mean(i, length));
                h.loudestAgo = h.seconds - 0.1 * (i + 0.5 * length);
            }
        for (std::size_t i = 0; i + 10 <= tenths.size(); i += 10)
            h.overTime.push_back(lufs(mean(i, 10)));
    }

    const std::size_t size = 8192;
    std::vector<double> spectrum(size / 2 + 1, 0.0), window(size);
    double windowPower = 0.0;
    for (std::size_t i = 0; i < size; ++i)
    {
        window[i] = 0.5 - 0.5 * std::cos(2.0 * kPi * i / size);
        windowPower += window[i] * window[i];
    }
    std::size_t pieces = 0;
    for (std::size_t from = 0; from == 0 || from + size <= n; from += size / 2, ++pieces)
    {
        // Both sides at once, as the two parts of a complex number.
        std::vector<std::complex<double>> x(size);
        for (std::size_t i = 0; i < size && from + i < n; ++i)
            x[i] = { window[i] * (s.left[from + i] - steady[0]), window[i] * (s.right[from + i] - steady[1]) };
        fft(x);
        for (std::size_t k = 1; k < size / 2; ++k)
            spectrum[k] += std::norm(x[k]) + std::norm(x[size - k]);
    }
    double all = 0.0, weight = 0.0, magnitude = 0.0, inBand[kNumBands] = {};
    for (std::size_t k = 1; k < size / 2; ++k)
    {
        const double hz = k * s.sampleRate / size, p = spectrum[k] / (pieces * windowPower * size * 2.0); // the mean square of one side
        all += p;
        weight += hz * std::sqrt(p);
        magnitude += std::sqrt(p);
        for (int b = 0; b < kNumBands; ++b)
            if (hz >= kBands[b].from && hz < kBands[b].to)
                inBand[b] += p;
    }
    for (int b = 0; b < kNumBands; ++b)
    {
        h.bands[b] = power(inBand[b]);
        h.share[b] = all > 0.0 ? inBand[b] / all : 0.0;
    }
    h.brightness = magnitude > 0.0 ? weight / magnitude : 0.0;
    findPitch(s, h);
    return h;
}

std::vector<std::string> standsOut(const Heard& h)
{
    std::vector<std::string> all;
    const double steady = std::abs(h.steadyVolts[0]) > std::abs(h.steadyVolts[1]) ? h.steadyVolts[0] : h.steadyVolts[1];
    if (h.isSilent)
        all.push_back("nothing is heard");
    else if (h.clipped > 2)
        all.push_back(said("it reaches 10 V on %.0f samples, so an audio interface clips it", h.clipped));
    else if (h.truePeak > -1.0)
        all.push_back(said("the peaks come within a dB of clipping an audio interface: %.1f dB", h.truePeak));
    if (std::abs(steady) > 0.25)
        all.push_back(said("there is a constant voltage of %.2f V, which is not heard but takes headroom and clicks when it starts and stops: a high-pass removes it", steady));
    if (h.isSilent)
        return all;
    if (h.loudness > -9.0)
        all.push_back(said("it is very loud: %.1f LUFS", h.loudness));
    if (h.monoLoss > 4.0)
        all.push_back(said("the sides cancel each other: in mono it loses %.1f dB", h.monoLoss));
    if (h.lowCorrelation < 0.5 && h.share[0] + h.share[1] > 0.1)
        all.push_back("the lows below 150 Hz differ between the sides, which weakens them in mono and on vinyl");
    if (std::abs(h.rms[0] - h.rms[1]) > 3.0)
        all.push_back(said(h.rms[0] > h.rms[1] ? "the left side is %.1f dB louder" : "the right side is %.1f dB louder", std::abs(h.rms[0] - h.rms[1])));
    if (h.share[0] > 0.6)
        all.push_back(said("%.0f %% of the energy is below 60 Hz, where small speakers play nothing", 100.0 * h.share[0]));
    return all;
}

std::string noteName(double hz)
{
    static const char* const names[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    if (hz <= 0.0)
        return "";
    const double exact = 69.0 + 12.0 * std::log2(hz / 440.0);
    const int note = static_cast<int>(std::lround(exact)), cents = static_cast<int>(std::lround(100.0 * (exact - note)));
    std::string s = names[((note % 12) + 12) % 12] + std::to_string(static_cast<int>(std::floor(note / 12.0)) - 1);
    if (std::abs(cents) >= 10)
        s += (cents > 0 ? " +" : " ") + std::to_string(cents) + " cents";
    return s;
}

} // namespace el13
