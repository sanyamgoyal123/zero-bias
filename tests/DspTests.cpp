#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>
#include <string_view>

#include "analysis/HintTracker.h"
#include "core/ParameterIDs.h"
#include "dsp/ABSwitcher.h"
#include "dsp/LufsMeter.h"
#include "dsp/MonitorProcessor.h"
#include "dsp/TruePeakMeter.h"

namespace {
	juce::AudioBuffer<float> makeStereoSine(double sampleRate, double freqHz, float amplitude, int numSamples) {
		juce::AudioBuffer<float> buf(2, numSamples);
		const double inc = juce::MathConstants<double>::twoPi * freqHz / sampleRate;
		for (int i = 0; i < numSamples; ++i) {
			const float s = amplitude * static_cast<float>(std::sin(inc * i));
			buf.setSample(0, i, s);
			buf.setSample(1, i, s);
		}
		return buf;
	}

	float feedMeter(LufsMeter& meter, const juce::AudioBuffer<float>& signal, int blockSize = 512) {
		float lastLufs = -70.0f;
		juce::AudioBuffer<float> block(signal.getNumChannels(), blockSize);

		for (int pos = 0; pos + blockSize <= signal.getNumSamples(); pos += blockSize) {
			for (int ch = 0; ch < signal.getNumChannels(); ++ch)
				block.copyFrom(ch, 0, signal, ch, pos, blockSize);

			lastLufs = meter.processBlock(block);
		}
		return lastLufs;
	}
} // namespace

TEST_CASE("LufsMeter handles silence cleanly", "[lufs]") {
	LufsMeter meter;
	meter.prepare(48000.0);

	juce::AudioBuffer<float> silence(2, 48000);
	silence.clear();

	const float lufs = feedMeter(meter, silence);
	REQUIRE(std::isfinite(lufs));
	REQUIRE(lufs <= -65.0f);
}

TEST_CASE("LufsMeter tracks 1 kHz sine linearity within +/- 0.1 dB", "[lufs]") {
	constexpr double sr = 48000.0;
	constexpr int fourSeconds = static_cast<int>(sr * 4.0);

	LufsMeter meterA, meterB;
	meterA.prepare(sr);
	meterB.prepare(sr);

	// 0.5 amplitude (-6.02 dBFS) vs 0.25 amplitude (-12.04 dBFS)
	auto loudSine = makeStereoSine(sr, 1000.0, 0.5f, fourSeconds);
	auto quietSine = makeStereoSine(sr, 1000.0, 0.25f, fourSeconds);

	const float lufsLoud = feedMeter(meterA, loudSine);
	const float lufsQuiet = feedMeter(meterB, quietSine);

	// Halving amplitude MUST drop LUFS by exactly 6.0206 dB
	const float deltaDb = lufsLoud - lufsQuiet;
	REQUIRE_THAT(deltaDb, Catch::Matchers::WithinAbs(6.0206, 0.1));
}

TEST_CASE("LufsMeter matches ITU-R BS.1770 1 kHz stereo reference", "[lufs]") {
	constexpr double sr = 48000.0;
	constexpr int fourSeconds = static_cast<int>(sr * 4.0);

	LufsMeter meter;
	meter.prepare(sr);

	// Full-scale (1.0) stereo 1 kHz sine = -0.691 LUFS under ITU-R BS.1770-4
	auto fullScale = makeStereoSine(sr, 1000.0, 1.0f, fourSeconds);
	const float lufs = feedMeter(meter, fullScale);

	REQUIRE_THAT(lufs, Catch::Matchers::WithinAbs(-0.691, 0.2));
}

TEST_CASE("ABSwitcher crossfades cleanly without NaN or Inf", "[ab]") {
	ABSwitcher switcher;
	switcher.prepare(48000.0);

	auto mixBuf = makeStereoSine(48000.0, 440.0, 0.5f, 1024);
	auto refBuf = makeStereoSine(48000.0, 880.0, 0.5f, 4096);
	int playhead = 0;

	// Flip from A to B with -6 dB gain match applied
	const float gainB = juce::Decibels::decibelsToGain(-6.0f);
	switcher.process(mixBuf, &refBuf, playhead, true, true, gainB);

	for (int ch = 0; ch < 2; ++ch) {
		for (int i = 0; i < mixBuf.getNumSamples(); ++i) {
			const float s = mixBuf.getSample(ch, i);
			REQUIRE(std::isfinite(s));
			REQUIRE(std::abs(s) <= 1.0f);
		}
	}
}
TEST_CASE("MonitorProcessor Mono and Side matrix math is exact", "[monitor]") {
	MonitorProcessor mon;
	mon.prepare(48000.0, 512);

	// Identical L and R signal -> Side MUST cancel to 0.0
	auto monoSig = makeStereoSine(48000.0, 440.0, 0.5f, 512);
	mon.process(monoSig, MonitorProcessor::BandSolo::Off,
		MonitorProcessor::StereoMode::Side,
		MonitorProcessor::SpeakerMode::Studio);

	REQUIRE(monoSig.getMagnitude(0, 512) < 1e-6f);

	// Opposite polarity L = +0.5, R = -0.5 -> Mono MUST cancel to 0.0
	juce::AudioBuffer<float> antiPhase(2, 512);
	for (int i = 0; i < 512; ++i) {
		antiPhase.setSample(0, i, 0.5f);
		antiPhase.setSample(1, i, -0.5f);
	}
	mon.process(antiPhase, MonitorProcessor::BandSolo::Off,
		MonitorProcessor::StereoMode::Mono,
		MonitorProcessor::SpeakerMode::Studio);

	REQUIRE(antiPhase.getMagnitude(0, 512) < 1e-6f);
}

TEST_CASE("MonitorProcessor Band Solo and Speaker Emulation stay finite across sample rates", "[monitor]") {
	for (double sr : {44100.0, 48000.0, 96000.0}) {
		MonitorProcessor mon;
		mon.prepare(sr, 512);

		for (auto spk : {MonitorProcessor::SpeakerMode::Phone,
				 MonitorProcessor::SpeakerMode::Laptop,
				 MonitorProcessor::SpeakerMode::Car}) {
			auto buf = makeStereoSine(sr, 1000.0, 0.5f, 512);
			mon.process(buf, MonitorProcessor::BandSolo::Mid,
				MonitorProcessor::StereoMode::Stereo, spk);

			for (int ch = 0; ch < 2; ++ch)
				for (int i = 0; i < 512; ++i)
					REQUIRE(std::isfinite(buf.getSample(ch, i)));
		}
	}
}

TEST_CASE("MonitorProcessor 4-band profile isolates sub vs high sine waves", "[monitor]") {
	constexpr double sr = 48000.0;
	auto subSine = makeStereoSine(sr, 60.0, 0.5f, 48000);
	auto highSine = makeStereoSine(sr, 8000.0, 0.5f, 48000);

	auto subProf = MonitorProcessor::measureTrackBandProfile(subSine, sr);
	auto highProf = MonitorProcessor::measureTrackBandProfile(highSine, sr);

	// 60 Hz energy should dominate Band 0 (Sub); 8 kHz should dominate Band 3 (High)
	REQUIRE(subProf[0] > subProf[3] + 20.0f);
	REQUIRE(highProf[3] > highProf[0] + 20.0f);
}
TEST_CASE("Loop-aware LUFS measures only the selected slice", "[lufs]") {
	constexpr double sr = 48000.0;
	const int twoSec = static_cast<int>(sr * 2.0);
	juce::AudioBuffer<float> buf(2, twoSec * 2);

	// First 2s: quiet (-20 dB), Second 2s: loud (-6 dB)
	auto quiet = makeStereoSine(sr, 1000.0, 0.1f, twoSec);
	auto loud = makeStereoSine(sr, 1000.0, 0.5f, twoSec);

	for (int ch = 0; ch < 2; ++ch) {
		buf.copyFrom(ch, 0, quiet, ch, 0, twoSec);
		buf.copyFrom(ch, twoSec, loud, ch, 0, twoSec);
	}

	const float quietLufs = LufsMeter::measureIntegratedLufs(buf, sr, 0, twoSec);
	const float loudLufs = LufsMeter::measureIntegratedLufs(buf, sr, twoSec, twoSec);

	// 0.5 vs 0.1 amplitude = ~13.98 dB difference
	REQUIRE_THAT(loudLufs - quietLufs, Catch::Matchers::WithinAbs(13.98, 0.3));
}

TEST_CASE("MonitorProcessor phase correlation detects in-phase vs anti-phase", "[monitor]") {
	MonitorProcessor mon;
	mon.prepare(48000.0, 512);

	auto inPhase = makeStereoSine(48000.0, 440.0, 0.5f, 48000);
	REQUIRE(mon.analyzePhaseCorrelation(inPhase) > 0.95f);

	mon.reset();
	juce::AudioBuffer<float> antiPhase(2, 48000);
	for (int i = 0; i < 48000; ++i) {
		const float s = 0.5f * static_cast<float>(std::sin(2.0 * juce::MathConstants<double>::pi * 440.0 * i / 48000.0));
		antiPhase.setSample(0, i, s);
		antiPhase.setSample(1, i, -s);
	}
	REQUIRE(mon.analyzePhaseCorrelation(antiPhase) < -0.95f);
}

TEST_CASE("Locked Parameter and State IDs remain unchanged", "[compat]") {
	REQUIRE(std::string_view(ParamIDs::listenB) == "listen_b");
	REQUIRE(std::string_view(ParamIDs::autoMatch) == "auto_match");
	REQUIRE(std::string_view(ParamIDs::dawSync) == "daw_sync");
	REQUIRE(std::string_view(ParamIDs::bandSolo) == "band_solo");
	REQUIRE(std::string_view(ParamIDs::stereoMode) == "stereo_mode");
	REQUIRE(std::string_view(ParamIDs::speakerMode) == "speaker_mode");
	REQUIRE(std::string_view(ParamIDs::refTrim) == "ref_trim");
	REQUIRE(std::string_view(ParamIDs::streamMode) == "stream_mode");
	REQUIRE(std::string_view(ParamIDs::tonalMatchPreview) == "tonal_match_preview");

	REQUIRE(std::string_view(StateIDs::root) == "ZeroBiasState");
	REQUIRE(std::string_view(StateIDs::schemaVersion) == "schemaVersion");
}
TEST_CASE("HintTracker separates timeline CLIP/PHASE from session tonal balance", "[hints]") {
	HintTracker tracker;
	std::array<float, 4> flat{0.0f, 0.0f, 0.0f, 0.0f};
	std::array<float, 4> hotSub{5.0f, 0.0f, 0.0f, 0.0f};

	// 1. Timeline CLIP across 10..12 with negative ceiling (-2.0 dB): -0.4 dBFS is worst
	tracker.recordBlock(10.2, -1.5f, -2.0f, 0.9f, -0.15f, true, hotSub, 3.0f);
	tracker.recordBlock(11.2, -0.4f, -2.0f, 0.9f, -0.15f, true, hotSub, 3.0f);
	tracker.recordBlock(12.2, -1.2f, -2.0f, 0.9f, -0.15f, true, hotSub, 3.0f);
	tracker.flushPending();

	auto timeline = tracker.buildTimelineHints();
	REQUIRE(timeline.size() == 1);
	REQUIRE(timeline[0].flag == HintTracker::kClip);
	REQUIRE(timeline[0].startSec == 10);
	REQUIRE(timeline[0].endSec == 12);
	REQUIRE_THAT(timeline[0].worstValue, Catch::Matchers::WithinAbs(-0.4, 0.01));

	// 2. Pausing mid-second on 11 must NOT split 10-12
	tracker.recordBlock(11.1, -6.0f, -2.0f, 0.9f, -0.15f, true, flat, 3.0f);
	tracker.flushPending();
	REQUIRE(tracker.buildTimelineHints().size() == 1);

	// 3. Session tonal hint should report SUB +
	auto tonal = tracker.buildTonalHints(120.0f, 500.0f, 4000.0f, 3.0f);
	REQUIRE(tonal.size() == 1);
	REQUIRE(tonal[0].badge == "SUB +");

	// 4. Clearing tonal hints (e.g., on ref/loop switch) preserves CLIP timeline
	tracker.clearTonalHints();
	REQUIRE(tracker.buildTonalHints(120.0f, 500.0f, 4000.0f, 3.0f).empty());
	REQUIRE(tracker.buildTimelineHints().size() == 1);
}

TEST_CASE("TruePeakMeter catches inter-sample peaks above sample peak", "[truepeak]") {
	constexpr double sr = 48000.0;
	TruePeakMeter tp;
	tp.prepare(sr, 512);

	// fs/4 sine shifted by 45 deg: samples are +/-0.7071 (-3.01 dBFS), true continuous peak is 1.0 (0.0 dBTP)
	const int numSamples = 2048;
	juce::AudioBuffer<float> buf(2, numSamples);
	for (int i = 0; i < numSamples; ++i) {
		const float s = static_cast<float>(std::sin(juce::MathConstants<double>::halfPi * i + juce::MathConstants<double>::pi * 0.25));
		buf.setSample(0, i, s);
		buf.setSample(1, i, s);
	}

	const float samplePeak = buf.getMagnitude(0, numSamples);
	const float truePeak = tp.processBlock(buf);

	REQUIRE_THAT(samplePeak, Catch::Matchers::WithinAbs(0.7071, 0.01));
	REQUIRE(truePeak > 0.95f);
	REQUIRE(std::isfinite(truePeak));
}

TEST_CASE("MonitorProcessor tonal match preview attenuates hot bands smoothly", "[monitor]") {
	constexpr double sr = 48000.0;
	MonitorProcessor mon;
	mon.prepare(sr, 512);

	// 60 Hz sub sine; simulate mix being +6 dB heavier in Sub than reference
	auto subSig = makeStereoSine(sr, 60.0, 0.5f, 4096);
	const std::array<float, 4> hotSubDelta{6.0f, 0.0f, 0.0f, 0.0f};

	mon.process(subSig, MonitorProcessor::BandSolo::Off,
		MonitorProcessor::StereoMode::Stereo,
		MonitorProcessor::SpeakerMode::Studio,
		true, hotSubDelta);

	// Measure settled tail (after 50ms ramp): -6 dB should roughly halve 0.5 amplitude to ~0.25
	const float tailPeak = subSig.getMagnitude(3072, 1024);
	REQUIRE(std::isfinite(tailPeak));
	REQUIRE(tailPeak < 0.30f);
	REQUIRE(tailPeak > 0.18f);
}

TEST_CASE("LufsMeter integrated relative gate ignores quiet intro and supports > 0 LUFS", "[lufs]") {
	constexpr double sr = 48000.0;
	const int twoSec = static_cast<int>(sr * 2.0);
	juce::AudioBuffer<float> buf(2, twoSec * 2);

	// 2s quiet intro (~-30 dB) + 2s loud drop (~-6 dB): relative gate should exclude the quiet intro
	auto quiet = makeStereoSine(sr, 1000.0, 0.03f, twoSec);
	auto loud = makeStereoSine(sr, 1000.0, 0.5f, twoSec);
	for (int ch = 0; ch < 2; ++ch) {
		buf.copyFrom(ch, 0, quiet, ch, 0, twoSec);
		buf.copyFrom(ch, twoSec, loud, ch, 0, twoSec);
	}

	const float combinedLufs = LufsMeter::measureIntegratedLufs(buf, sr);
	const float loudOnlyLufs = LufsMeter::measureIntegratedLufs(loud, sr);
	REQUIRE_THAT(combinedLufs, Catch::Matchers::WithinAbs(loudOnlyLufs, 0.5));

	// Hot 32-bit float signal (+6 dB above full scale) must NOT clamp at 0.0 LUFS
	LufsMeter hotMeter;
	hotMeter.prepare(sr);
	auto hotSine = makeStereoSine(sr, 1000.0, 2.0f, static_cast<int>(sr * 4.0));
	REQUIRE(feedMeter(hotMeter, hotSine) > 4.0f);
}

TEST_CASE("HintTracker handles timestamps past 10 minutes and ignores past 60 minutes", "[hints]") {
	HintTracker tracker;
	std::array<float, 4> flat{0.0f, 0.0f, 0.0f, 0.0f};

	// Clip at 12:30 (750s) should log at 750s, not clamp to 599s
	tracker.recordBlock(750.2, 0.5f, -0.1f, 0.9f, -0.15f, false, flat, 3.0f);
	tracker.flushPending();

	// Clip past 60:00 (3605s) must be ignored instead of piling onto 59:59
	tracker.recordBlock(3605.2, 1.0f, -0.1f, 0.9f, -0.15f, false, flat, 3.0f);
	tracker.flushPending();

	auto timeline = tracker.buildTimelineHints();
	REQUIRE(timeline.size() == 1);
	REQUIRE(timeline[0].startSec == 750);
	REQUIRE(timeline[0].endSec == 750);
}