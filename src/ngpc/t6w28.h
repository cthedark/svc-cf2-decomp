// license:BSD-3-Clause
// copyright-holders:Wilbert Pol
//
// Adapted for cvs-cf2-decomp from MAME src/devices/sound/t6w28.h (commit 6f9a2f023e1a).
// The MAME device/stream base classes are replaced by a minimal sound_stream
// stand-in so the generation code compiles unchanged.
#ifndef MAME_SOUND_T6W28_H
#define MAME_SOUND_T6W28_H

#pragma once

#include <cstdint>
#include <functional>

using offs_t = std::uint32_t;

// cvs-cf2-decomp: buffer that sound_stream_update() writes stereo samples into.
struct sound_stream
{
	int16_t *out[2] = { nullptr, nullptr };
	int count = 0;
	int samples() const { return count; }
	void put_int(int ch, int index, int32_t value, int32_t range)
	{
		int32_t v = int32_t(int64_t(value) * 32767 / range);
		out[ch][index] = int16_t(v > 32767 ? 32767 : (v < -32768 ? -32768 : v));
	}
};

class t6w28_device
{
public:
	explicit t6w28_device(uint32_t clock);

	void write(offs_t offset, uint8_t data);
	void set_enable(bool enable);

	// cvs-cf2-decomp: output rate is clock/16; generate `stream.count` samples.
	void sound_stream_update(sound_stream &stream);
	int sample_rate() const { return m_sample_rate; }
	std::function<void()> sync;  // called before a register write

protected:
	void device_start();
	void set_gain(int gain);

private:
	uint32_t m_clock;
	int m_sample_rate;
	int m_vol_table[16];    /* volume table         */
	int32_t m_register[16];   /* registers */
	int32_t m_last_register[2];   /* last register written */
	int32_t m_volume[8];  /* volume of voice 0-2 and noise */
	uint32_t m_rng[2];        /* noise generator      */
	int32_t m_noise_mode[2];  /* active noise mode */
	int32_t m_feedback_mask;     /* mask for feedback */
	int32_t m_whitenoise_taps;   /* mask for white noise taps */
	int32_t m_whitenoise_invert; /* white noise invert flag */
	int32_t m_period[8];
	int32_t m_count[8];
	int32_t m_output[8];
	bool m_enabled = false;
};

#endif // MAME_SOUND_T6W28_H
