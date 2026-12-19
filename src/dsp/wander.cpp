#include "wander.h"

namespace wander {

namespace {

const float kCentreSeconds = 0.012f; // how late it is on average
const float kFurthestSeconds = 0.006f;
const float kQuickest = 0.015f, kSlowest = 0.6f; // seconds to get near a new place
// Seconds it may stray for each second it takes to get there. Going from one end to the other
// then bends the pitch by 6 %, a semitone.
const float kStrayPerSecond = 0.0816f;
const float kOpenHz = 16000.0f, kClosedHz = 160.0f;
const float kClosedGain = 0.4f;

} // namespace

void Wander::prepare(double sampleRate)
{
    sampleRate_ = sampleRate;
    level_.prepare(sampleRate);
    for (auto& side : sides_)
    {
        side.line.prepare(static_cast<int>((kCentreSeconds + kFurthestSeconds) * static_cast<float>(sampleRate)) + 4);
        side.filter.setSampleRate(sampleRate);
    }
    plain_.prepare(sampleRate);
    strayed_.prepare(sampleRate);
    out_.prepare(sampleRate);
    secondsToGetThere_ = 0.0f;
    set(settings_);
    reset();
}

void Wander::reset() noexcept
{
    level_.reset();
    for (auto& side : sides_)
    {
        side.line.clear();
        side.filter.reset();
        side.place = side.waited = side.wait = side.goal = side.first = side.second = 0.0f;
    }
    plain_.snap();
    strayed_.snap();
    out_.snap();
    untilLook_ = 0;
    isFresh_ = true;
}

void Wander::set(const Settings& s) noexcept
{
    if (s.smooth != settings_.smooth || secondsToGetThere_ == 0.0f)
    {
        secondsToGetThere_ = kQuickest * std::pow(kSlowest / kQuickest, clampTo(s.smooth, 0.0f, 1.0f));
        glide_ = stepFor(static_cast<double>(secondsToGetThere_), sampleRate_);
    }
    // The strayed sound is a sound of its own, so the two share by power and the mix keeps its loudness.
    const float share = clampTo(s.mix, 0.0f, 1.0f), angle = 1.57079633f * share;
    plain_.setTarget(share < 1.0f ? std::cos(angle) : 0.0f);
    strayed_.setTarget(std::sin(angle));
    out_.setTarget(std::pow(10.0f, 0.05f * s.levelDb));
    settings_ = s;
}

void Wander::look() noexcept
{
    const float loudness = level_.loudness();
    const float touch = clampTo(settings_.touch, -1.0f, 1.0f);
    const float byTouch = 1.0f - std::abs(touch) * (touch > 0.0f ? 1.0f - loudness : loudness);
    const float furthest = std::min(kFurthestSeconds, kStrayPerSecond * secondsToGetThere_);
    const float reach = std::pow(clampTo(settings_.depth, 0.0f, 1.0f), 1.5f) * byTouch * furthest * static_cast<float>(sampleRate_);

    for (auto& side : sides_)
    {
        side.waited += settings_.rateHz * static_cast<float>(kLookEvery / sampleRate_);
        if (side.waited < side.wait)
            continue;
        side.waited = 0.0f;
        side.wait = 0.3f + 1.4f * random_.next();
        side.place = random_.bothWays();
    }
    const float apart = clampTo(settings_.width, 0.0f, 1.0f);
    sides_[0].goal = reach * sides_[0].place;
    sides_[1].goal = reach * (sides_[0].place + apart * (sides_[1].place - sides_[0].place));

    const float closed = clampTo(settings_.bloom, 0.0f, 1.0f) * (1.0f - loudness);
    gainGoal_ = 1.0f - (1.0f - kClosedGain) * closed;
    if (isFresh_)
        gain_ = gainGoal_;
    const float cutoff = kOpenHz * std::pow(kClosedHz / kOpenHz, closed);
    for (auto& side : sides_)
        side.filter.set(cutoff, isFresh_ ? 0 : static_cast<int>(kLookEvery));
    isFresh_ = false;
}

void Wander::process(float& left, float& right) noexcept
{
    level_.process(left, right);
    if (--untilLook_ <= 0)
    {
        untilLook_ = kLookEvery;
        look();
    }
    gain_ += (gainGoal_ - gain_) / static_cast<float>(4 * kLookEvery);

    const float centre = kCentreSeconds * static_cast<float>(sampleRate_);
    const float plain = plain_.next(), strayed = strayed_.next(), out = out_.next();
    float* const channels[2] = { &left, &right };
    for (std::size_t i = 0; i < 2; ++i)
    {
        auto& side = sides_[i];
        side.first += glide_ * (side.goal - side.first);
        side.second += glide_ * (side.first - side.second);
        side.line.push(*channels[i]);
        const float late = gain_ * side.filter.process(side.line.read(centre + side.second));
        *channels[i] = out * (plain * *channels[i] + strayed * late);
    }
}

} // namespace wander
