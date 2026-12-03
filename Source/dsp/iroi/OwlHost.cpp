// Hypnos: host bridge for the OWL SDK, so Befaco's Iroi DSP runs outside VCV Rack.
//
// Adapted from OwlSDKIntegration.hpp in Befaco's VCV Rack plugin
// (https://github.com/VCVRack/Befaco, src/OwlSDKIntegration.hpp),
// Copyright (C) VCV and contributors, GPL-3.0-or-later.
// Changes for Hypnos: removed every rack:: dependency (logging, engine sample rate),
// made the sample rate a per-thread value set by IroiEngine, silenced console output.
//
// This program is free software: you can redistribute it and/or modify it under the terms
// of the GNU General Public License version 3 as published by the Free Software Foundation.
// It is distributed WITHOUT ANY WARRANTY; see the GNU General Public License for details.

#include <cstdio>
#include <cstdlib>
#include <cstdint>

#include "Patch.h"
#include "AudioBuffer.h"
#include "MemoryBuffer.hpp"
#include "Resource.h"

namespace hypnos
{
// Set by IroiEngine right before it creates or rebuilds the patch on the same thread.
thread_local float owlSampleRate = 48000.f;
constexpr int kOwlBlockSize = 32;
} // namespace hypnos

int errorcode = 0;

struct ProgramVector {};
ProgramVector programVector;

extern "C" {
void error(int8_t code, const char*)
{
    errorcode = code != 0 ? code : -1;
}

void vApplicationMallocFailedHook(void) {}

// Hardware-only bridges: Hypnos reads LEDs and state directly from each patch instance.
void doSetButton(uint8_t, uint16_t, uint16_t) {}
void doSetPatchParameter(uint8_t, int16_t) {}

void assert_failed(const char*, const char*, int)
{
    errorcode = -1;
}
}

static const char hexnumerals[] = "0123456789abcdef";

char* msg_itoa(int val, int base)
{
    static char buf[13] = {0};
    int i = 11;
    unsigned int part = (unsigned int) std::abs(val);
    do
    {
        buf[i--] = hexnumerals[part % base];
        part /= base;
    } while (part && i);
    if (val < 0)
        buf[i--] = '-';
    return &buf[i + 1];
}

char* msg_ftoa(float val, int base)
{
    static char buf[16] = {0};
    int i = 14;
    unsigned int part = (unsigned int) std::abs((int) ((val - int(val)) * 100));
    do
    {
        buf[i--] = hexnumerals[part % base];
        part /= base;
    } while (i > 12);
    buf[i--] = '.';
    part = (unsigned int) std::abs(int(val));
    do
    {
        buf[i--] = hexnumerals[part % base];
        part /= base;
    } while (part && i);
    if (val < 0.0f)
        buf[i--] = '-';
    return &buf[i + 1];
}

void debugMessage(char const*, int) {}
void debugMessage(char const*, float) {}
void debugMessage(char const*, int, int) {}
void debugMessage(char const*, float, float) {}
void debugMessage(char const*, int, int, int) {}
void debugMessage(char const*, float, float, float) {}
void debugMessage(char const*) {}

const uint16_t Patch::ON = 4095;
const uint16_t Patch::OFF = 0;

Patch::Patch() {}
Patch::~Patch() {}

Resource* Patch::getResource(char const* name)
{
    return Resource::load(name);
}

void Patch::registerParameter(PatchParameterId, const char*) {}

float Patch::getElapsedBlockTime() { return 0; }
int Patch::getElapsedCycles() { return 0; }

void Patch::processMidi(MidiMessage) {}
void Patch::sendMidi(MidiMessage) {}

float Patch::getSampleRate() { return hypnos::owlSampleRate; }
int Patch::getBlockSize() { return hypnos::kOwlBlockSize; }
float Patch::getBlockRate() { return hypnos::owlSampleRate / hypnos::kOwlBlockSize; }
int Patch::getNumberOfChannels() { return 2; }

float Patch::getParameterValue(PatchParameterId) { return 0.0f; }
void Patch::setParameterValue(PatchParameterId, float) {}
void Patch::setButton(PatchButtonId, uint16_t, uint16_t) {}
bool Patch::isButtonPressed(PatchButtonId) { return false; }

AudioBuffer* AudioBuffer::create(int channels, int samples)
{
    return new ManagedMemoryBuffer(channels, samples);
}
AudioBuffer::~AudioBuffer() {}
void AudioBuffer::destroy(AudioBuffer* buffer)
{
    delete buffer;
}
