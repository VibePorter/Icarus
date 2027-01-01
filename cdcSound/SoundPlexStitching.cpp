#include <algorithm>
#include <cmath>
#include "SoundPlexStitching.h"
#include "Voice.h"
#include "cdcResource/ResolveSection.h"
#include "cdcResource/WaveSection.h"

namespace cdc {

// None for what cannot be a time. Retail rounds points and delays, but cuts off differences and the time that has passed
static int64_t toTicks(double seconds, double round = .5) {
	return seconds > -3600. && seconds < 3600. ? int64_t(seconds * AudioDevice::mixClockRate + round) : 0;
}

static uint64_t elapsedTicks(float seconds) { return uint64_t(std::max<int64_t>(toTicks(seconds, 0.), 0)); }

SoundPlexStitching::SoundPlexStitching( // 0x771030
	const dtp::SoundPlex::Stitching& data,
	Controls *controls,
	Controls3d *controls3d,
	SoundOwner *owner)
:
	SoundPlex(controls, controls3d, owner)
{
	SetState(data.m_numParts ? 2 : 5);
	if (!data.m_numParts)
		return;
	m_part = data.m_parts[0];
	m_points.assign(m_part.m_points, m_part.m_points + m_part.m_numPoints);
	m_part.m_points = nullptr;
}

SoundPlexStitching::~SoundPlexStitching() {
	delete m_first;
	delete m_second;
}

VoiceImpl *SoundPlexStitching::Start(uint32_t id, uint64_t at, uint64_t *length) {
	Wave *wave = ((WaveSection*)g_resolveSections[6])->WaveFind(id);
	if (!wave || !wave->sample)
		return nullptr;
	auto *voice = static_cast<VoiceImpl*>(Voice::s_voiceCollection.Create(wave->sample));
	if (!voice)
		return nullptr;
	if (length)
		*length = wave->sample->GetMixLength();
	voice->SetControls(m_controls, m_controls3d);
	voice->StartAt(at);
	return voice;
}

SoundPlexStitching::Switch SoundPlexStitching::FindSwitch( // 0x5F8A90
	const std::vector<dtp::SoundPlex::Stitching::Point>& points,
	uint64_t start, uint64_t length, uint64_t elapsed, uint64_t now)
{
	const uint64_t earliest = std::max(now, start + elapsed), since = earliest > start ? earliest - start : 0;
	const uint64_t position = length && since ? (since - 1) % length + 1 : since; // the very end still belongs to a round
	size_t i = 0;
	while (i < points.size() && toTicks(double(points[i].m_time) + points[i].m_window) <= int64_t(position))
		i++;
	// A point can be chosen for a while after its time. If that has been mixed already, one of the next has to do
	uint64_t at = i < points.size() ? start + (since - position) + uint64_t(std::max<int64_t>(toTicks(points[i].m_time), 0)) : 0;
	for (size_t tries = 0; i < points.size() && tries <= 2 * points.size(); tries++) { // retail has no limit
		if (at >= now)
			return {int(i), at};
		const size_t next = (i + 1) % points.size();
		int64_t step = toTicks(double(points[next].m_time) - points[i].m_time, 0.);
		if (step < 0 || next == i) // in the next round. Retail never returns if there is only one point
			step += int64_t(length);
		if (step < 0)
			break;
		at += uint64_t(step);
		i = next;
	}
	return {-1, earliest};
}

SoundPlex *SoundPlexStitching::Update(float time) { // 0x7711F0
	if ((m_state & 0xF) == 5) {
		delete this;
		return nullptr;
	}
	const bool ends = (m_state & 0xF) == 4;
	if (!m_begun) {
		m_begun = true;
		if (!ends || (!m_points.empty() && m_points[0].m_time > 0.f)) {
			m_start = gAudioDevice->GetNextMixClock() + uint64_t(std::max<int64_t>(toTicks(m_part.m_delay), 0));
			m_first = Start(m_part.m_wave, m_start, &m_length);
		}
		if (!ends)
			SetState(3);
	}
	if (ends && m_first && !m_switched) {
		m_switched = true;
		const Switch to = FindSwitch(m_points, m_start, m_length, elapsedTicks(m_elapsed), gAudioDevice->GetNextMixClock());
		m_first->StopAt(to.at);
		if (to.point >= 0)
			m_second = Start(m_points[to.point].m_wave, to.at, nullptr);
	}
	for (VoiceImpl **voice : {&m_first, &m_second})
		if (*voice && (*voice)->m_bStoppedFMOD) {
			delete *voice;
			*voice = nullptr;
		}
	if (!m_first && !m_second) {
		delete this;
		return nullptr;
	}
	m_elapsed += std::max(time, 0.f);
	return this;
}

void SoundPlexStitching::End(EndType end) { // 0x770FA0
	const bool unheard = (m_state & 0xF) == 2;
	if ((m_state & 0xF) < 4)
		SetState(unheard && (end == k0 || end == k2 || end == k3) ? 5 : 4);
	if (end != k6)
		return;
	delete m_first;
	delete m_second;
	m_first = m_second = nullptr;
	SetState(5);
}

}
