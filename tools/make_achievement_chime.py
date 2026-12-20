"""Render the original unlock cue from oscillators. No samples or external dependencies."""
import argparse
from array import array
from math import exp, pi, sin, tanh
from pathlib import Path
import sys
import wave

RATE = 48000
LENGTH = 1.20


def voice(t, hz, fall, attack, sweep, settle):
    # Integrate a short exponential pitch glide so the oscillator stays continuous.
    phase = hz * (t + sweep * settle * (1 - exp(-t / settle)))
    return sin(2 * pi * phase) * (1 - exp(-t / attack)) * exp(-t / fall)


def strike(t):
    if t < 0:
        return 0.0
    # A rounded, springy tap followed by a brighter, sustained glass tone.
    tap = (0.52 * voice(t, 523.25, .048, .002, -.61, .014)
           + .22 * voice(t, 1049.0, .045, .001, -.43, .015)
           + .085 * voice(t, 2110.0, .037, .001, -.4, .008)
           + .33 * voice(t, 231.00, .049, .002, .71, .012))
    t -= .135
    if t < 0:
        return tap
    bell = (.53 * voice(t, 783.99, .145, .002, -.38, .008)
            + .30 * voice(t, 392.00, .094, .004, -.38, .009)
            + .155 * voice(t, 1569.6, .113, .002, -.19, .005)
            + .07 * voice(t, 2357.5, .055, .001, .16, .002)
            + .17 * voice(t, 1046.50, .173, .016, -.012, .025)
            + .09 * voice(t, 1567.98, .15, .024, .015, .015))
    return tap + bell


def render(path):
    count = round(RATE * LENGTH)
    dry = [strike(i / RATE) for i in range(count)]
    # Shared direct sound, short offset reflections and a short tail.
    samples = []
    for delays in ((.033, .079, .157, .234), (.041, .069, .144, .261)):
        channel = dry[:]
        for delay, gain in zip(delays, (.16, .13, .082, .044)):
            offset = round(delay * RATE)
            for i in range(offset, count):
                channel[i] += dry[i - offset] * gain
        # Several recirculating, low-level reflections soften the bell decay.
        for lag in (.0173, .0297, .0421):
            offset = round((lag + delays[0] * .1) * RATE)
            echo = [0.0] * offset
            for i, v in enumerate(dry):
                k = i % offset
                channel[i] += echo[k]
                echo[k] = v * .066 + echo[k] * .68
        for i in range(count):
            channel[i] = tanh(channel[i] * 1.04) * min(1., (count - 1 - i) / (RATE * .06))
        samples.append(channel)
    scale = 27000 / max(abs(v) for channel in samples for v in channel)
    pcm = array('h', (round(v * scale) for frame in zip(*samples) for v in frame))
    if sys.byteorder == 'big':
        pcm.byteswap()
    with wave.open(str(path), 'wb') as out:
        out.setparams((2, 2, RATE, 0, 'NONE', 'not compressed'))
        out.writeframes(pcm.tobytes())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="Output path for the 48 kHz stereo WAV")
    render(parser.parse_args().output)
