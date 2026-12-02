# EbbingRainbow Sacred Sci-Fi Music Stems — Commercial Provenance & Licensing

## Authorship & Ownership
- **Project**: EbbingRainbow (虹不我与)
- **Creator**: Project-original procedural DSP synthesis (`Scripts/generate_sacred_music.py`)
- **License / Commercial Status**: 100% original work created exclusively for this project. Full commercial rights retained by the project owner.

## Compliance Guarantees
- **Zero third-party audio recordings**: No external WAV/MP3/OGG files, SoundFonts, sample packs, or public-domain master recordings are used.
- **Zero third-party compositions / MIDI**: All harmonic progressions, voicings, and melodic phrases (unified in **D Dorian**) are defined directly as data inside `Scripts/generate_sacred_music.py`.
- **Zero generative AI audio**: No Suno, Udio, or neural audio synthesis models are used. No AI-generated audio disclosure is required on Steam or other storefronts.

## Synthesis Methodology
All 10 stereo 48 kHz / 16-bit PCM WAV files in `Content/Audio/Music/Source/` are deterministically synthesized from mathematical acoustic models (`SEED = 20261202`):
1. **Pipe Organ & Cold Synth (`SW_Sacred_Drone_Base`)**: Additive 16'/8'/4' organ ranks + filtered cold analog pad, circularly convolved with a procedural stereo cathedral impulse response (`RT60 ≈ 4.5s`).
2. **Northern Pine Wind (`SW_Sacred_Wind_North`)**: Spectral pink-noise bands with slow circular bandpass modulation.
3. **Wordless Choral Formants (`SW_Sacred_Choir_Phrase_01..04`)**: 6-voice micro-detuned glottal pulse synthesis routed through time-morphing 3-formant vocal filters ("Oo" ↔ "Oh/Ah") + procedural solo cello + cathedral reverb (`RT60 ≈ 6.5s`).
4. **Bowed Glass / Metal Harmonics & Sanctum Bells (`SW_Sacred_Harmonics_01..02`)**: Inharmonic modal synthesis + minor-third church bell partial series.
5. **Threat & Extraction Layers (`SW_Sacred_Threat_Layer`, `SW_Sacred_Extract_Pulse`)**: Low tremolo tension drone + pulsing organ pedal and 2s sanctum bell tolls, circularly wrapped for seamless looping.

## Deterministic Regeneration
To regenerate identical WAV files from scratch:
```powershell
uv run --no-project --with numpy --with scipy python Scripts/generate_sacred_music.py
```
