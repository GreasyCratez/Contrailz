    // Env Shape: 8 fall, 25 triangle, 42 square, 58 sine, 75 rise, 92 random (inside a zone: slower to faster repeats).
    // Env Time: 0..80 = 40 ms..8 s, 85 infinite, 95 repeat.
    void programs()
    {
        enum { Poly, Mono, Manual }; enum { Fall, Tri, Square, Sine, Rise, Random }; enum { Free, s8b, s4b, s2b, s1, s2, s4, s8, s8t, s16 };
        using namespace cz;
        prog("Init", {});
        // blur
        prog("Blur: First Light", {{pVoice, vBlur0}, {pTrigger, Mono}, {pShape, 58}, {pTime, 70}, {pDim, 30}});
        prog("Blur: Endless Runway", {{pVoice, vBlurDn}, {pTrigger, Mono}, {pTime, 85}, {pDim, 55}, {pWidth, 50}});
        prog("Blur: Two Suns", {{pVoice, vBlurBoth}, {pShape, 58}, {pTime, 76}, {pDim, 64}, {pWidth, 60}});
        prog("Blur: Vapor Choir", {{pVolume, -0.4f}, {pVoice, vBlurUp}, {pTrigger, Mono}, {pTime, 85}, {pDim, 48}, {pLDepth, 8}, {pLFreq, 48}, {pWidth, 70}});
        prog("Blur: Warbled Tape", {{pVolume, -0.7f}, {pVoice, vBlur0}, {pShape, 10}, {pTime, 66}, {pDim, 28}, {pLDepth, 10}, {pLFreq, 62}, {pTone, 62}, {pDrive, 18}});
        prog("Blur: Organ Hold", {{pVolume, -1.4f}, {pVoice, vBlur0}, {pTrigger, Mono}, {pShape, 42}, {pTime, 85}, {pDim, 0}});
        prog("Blur: Low Clouds", {{pVoice, vBlurDn}, {pShape, 75}, {pTime, 72}, {pDim, 52}, {pTone, 55}});
        prog("Blur: Bend The Sky", {{pVoice, vBlurUp}, {pTime, 78}, {pDim, 50}, {pLDepth, 48}, {pLShape, Tri}, {pLFreq, 12}, {pWidth, 40}});
        // synth
        prog("Synth: Hard Vector", {{pVolume, 0.6f}, {pVoice, vSynthA}, {pTrigger, Mono}, {pShape, 8}, {pTime, 52}, {pDim, 62}, {pDry, 40}});
        prog("Synth: Pluck And Shut", {{pVolume, 1.5f}, {pVoice, vSynthA}, {pTrigger, Mono}, {pShape, 8}, {pTime, 44}, {pDim, 30}, {pMod, 1}, {pLShape, Fall}, {pLDepth, 55}, {pLFreq, 66}, {pDry, 38}});
        prog("Synth: 1984 Pad", {{pVolume, 2.4f}, {pVoice, vSynthB}, {pShape, 58}, {pTime, 74}, {pDim, 66}, {pWidth, 50}, {pDry, 34}});
        prog("Synth: Night Flight", {{pVoice, vSynthB}, {pTrigger, Mono}, {pTime, 85}, {pDim, 52}, {pLDepth, 28}, {pLFreq, 22}, {pDry, 36}});
        prog("Synth: Acid Wing", {{pVolume, -0.9f}, {pVoice, vSynthA}, {pTrigger, Mono}, {pShape, 42}, {pTime, 48}, {pDim, 48}, {pLShape, Random}, {pLDepth, 64}, {pLFreq, 52}, {pSync, s2}, {pDrive, 40}, {pDry, 36}});
        prog("Synth: Sequenced Jet", {{pVolume, 2.0f}, {pVoice, vSynthA}, {pTrigger, Mono}, {pShape, 14}, {pTime, 95}, {pDim, 58}, {pDry, 38}});
        prog("Synth: Bass Under Glass", {{pVolume, -0.2f}, {pVoice, vSynthA}, {pTrigger, Mono}, {pShape, 42}, {pTime, 85}, {pDim, 26}, {pDry, 50}});
        // glitch
        prog("Glitch: Short Circuit", {{pVoice, vGlitchA}, {pTrigger, Mono}, {pShape, 42}, {pTime, 46}, {pDim, 10}});
        prog("Glitch: Chop Shop", {{pVoice, vGlitchA}, {pTrigger, Mono}, {pShape, 8}, {pTime, 60}, {pDim, 38}});
        prog("Glitch: Swirl", {{pVoice, vGlitchA}, {pShape, 58}, {pTime, 68}, {pDim, 60}});
        prog("Glitch: Long Echoes", {{pVoice, vGlitchA}, {pShape, 8}, {pTime, 72}, {pDim, 90}});
        prog("Glitch: Length Dice", {{pVoice, vGlitchA}, {pTrigger, Mono}, {pShape, 42}, {pTime, 64}, {pDim, 50}, {pLShape, Random}, {pLDepth, 100}, {pLFreq, 40}, {pSync, s2}});
        prog("Glitch: Interrupter", {{pVolume, -2.0f}, {pVoice, vGlitchB}, {pShape, 42}, {pTime, 58}, {pDry, 0}});
        prog("Glitch: Six Pockets", {{pVolume, -1.0f}, {pVoice, vGlitchB}, {pShape, 42}, {pTime, 85}, {pDim, 50}, {pLShape, Rise}, {pLDepth, 100}, {pSync, s1}, {pLFreq, 30}, {pDry, 30}});
        // swell
        prog("Swell: Slow Bow", {{pVolume, 1.8f}, {pVoice, vSwellA}, {pTrigger, Mono}, {pShape, 75}, {pTime, 18}, {pDim, 48}, {pDry, 0}});
        prog("Swell: Tide", {{pVolume, 0.6f}, {pTrigger, Mono}, {pVoice, vSwellA}, {pShape, 58}, {pTime, 26}, {pDim, 62}, {pDry, 0}, {pWidth, 50}});
        prog("Swell: Square Tremolo", {{pVolume, 1.8f}, {pVoice, vSwellA}, {pTrigger, Mono}, {pShape, 44}, {pTime, 95}, {pDim, 25}, {pDry, 0}});
        prog("Swell: Violin Fuzz", {{pVolume, 1.0f}, {pVoice, vSwellB}, {pTrigger, Mono}, {pShape, 25}, {pTime, 34}, {pDim, 42}, {pDry, 0}});
        prog("Swell: Lead From Nowhere", {{pVolume, 2.5f}, {pVoice, vSwellB}, {pTrigger, Mono}, {pShape, 58}, {pTime, 44}, {pDim, 68}, {pDry, 25}, {pWidth, 60}});
        // drive and drums
        prog("Drive: Hot Exhaust", {{pVolume, -1.8f}, {pVoice, vBlurDn}, {pTrigger, Mono}, {pShape, 8}, {pTime, 60}, {pDim, 30}, {pDrive, 62}, {pTone, 70}});
        prog("Drive: Broken Radio", {{pVolume, -1.3f}, {pVoice, vSynthB}, {pShape, 92}, {pTime, 95}, {pDim, 58}, {pDrive, 50}, {pTone, 52}, {pDry, 40}});
        prog("Drums: Snare Ghost", {{pVolume, -1.0f}, {pVoice, vBlur0}, {pTrigger, Mono}, {pShape, 8}, {pTime, 50}, {pDim, 45}, {pDry, 60}, {pSens, 45}});
        prog("Drums: Stutter Kit", {{pVolume, -0.4f}, {pVoice, vGlitchA}, {pTrigger, Mono}, {pShape, 42}, {pTime, 40}, {pDim, 38}, {pDry, 40}, {pSens, 50}});
        prog("Drums: Toned Kit", {{pVoice, vSynthB}, {pTrigger, Mono}, {pShape, 8}, {pTime, 48}, {pDim, 60}, {pDry, 60}, {pSens, 50}});
        prog("Hands: A And B", {{pVoice, vBlurBoth}, {pTrigger, Manual}, {pTime, 66}, {pDim, 50}, {pWidth, 40}});
        // bent
        prog("Bent: Melted Trail", {{pVoice, vBlurUp}, {pTime, 78}, {pDim, 46}, {bBend, 1}, {bFlutter, 75}, {bHaze, 40}});
        prog("Bent: Wrong Partials", {{pVoice, vBlur0}, {pTrigger, Mono}, {pTime, 74}, {bBend, 1}, {bSkew, 65}});
        prog("Bent: Phantom Pilot", {{pVolume, -0.5f}, {pVoice, vGlitchA}, {pShape, 42}, {pTime, 48}, {pDim, 35}, {bBend, 1}, {bMisfire, 70}, {bStatic, 30}});
        prog("Bent: Starved Synth", {{pVolume, 3.0f}, {pVoice, vSynthA}, {pTrigger, Mono}, {pTime, 70}, {pDim, 65}, {pDry, 42}, {bBend, 1}, {bStatic, 68}, {bSag, 40}});
        prog("Bent: Crosswind", {{pVoice, vBlur0}, {pTime, 78}, {pDim, 35}, {bBend, 1}, {bCross, 80}});
        prog("Bent: Falling Voltage", {{pVolume, -0.4f}, {pVoice, vBlurBoth}, {pShape, 8}, {pTime, 76}, {pDim, 60}, {bBend, 1}, {bSag, 85}, {bFlutter, 35}});
    }
