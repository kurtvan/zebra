// What a preset hears as bass, mid and treb (and their _att): each band's loudness against its own
// long average, from Butterchurn. In silence they read 1, as in projectM (Zebra: its
// Audio/Loudness.cpp).
//
// projectM jumps where silence meets sound, which a web page does all the time (a pointer that
// rests, a paused track): the first sound reads some 250, and after sound stops it reads 0 for the
// better part of a minute, then 1 in one frame. Here both are eased.

import type { ButterchurnVisualizer } from "butterchurn";

type AudioLevels = ButterchurnVisualizer["renderer"]["audioLevels"];

const SILENT_LOUDNESS = 0.001; // projectM's own limit.
const PAUSE_SECONDS = 2; // Less is a gap in the music, which reads 0 as in projectM.
const EASE_TO_SILENCE_SECONDS = 2;
const EASE_TO_SOUND_SECONDS = 0.25;
const SLOWEST_FPS = 15; // As Butterchurn reckons.
const LEARNT_FRAME = 50; // From this frame on, the long average follows slowly.

/** Has `levels` read 1 in silence from now on, and ease between silence and sound. */
export function readSilenceAsOne(levels: AudioLevels): void {
    const silence = new SilenceEasing(levels);
    levels.updateAudioLevels = (fps) => silence.hearFrame(fps);
}

/** How far the levels are from what the sound says to silence's 1, frame by frame. */
class SilenceEasing {
    private readonly levels: AudioLevels;
    private readonly hearSound: AudioLevels["updateAudioLevels"];
    private readonly loudnessBeforeSilence = new Float32Array(3); //!< The long averages.
    private silentShare = 1; //!< 1: the levels read 1. 0: they read what the sound says.
    private silentSeconds = 0;
    private framesOfSound = 0;

    constructor(levels: AudioLevels) {
        this.levels = levels;
        this.hearSound = levels.updateAudioLevels.bind(levels);
        // Nothing heard yet, as projectM starts. Butterchurn starts the averages at 1, which
        // takes 18 s to fade.
        levels.avg.fill(0);
        levels.longAvg.fill(0);
        levels.val.fill(1);
        levels.att.fill(1);
    }

    hearFrame(fps: number): void {
        const { levels } = this;
        const elapsed = 1 / Math.max(fps, SLOWEST_FPS);
        if (this.silentSeconds === 0)
            this.loudnessBeforeSilence.set(levels.longAvg);

        // The long average learns fast from the first sound, whenever that comes. Not from a gap
        // after it, which would have it forget.
        const isGap = this.silentSeconds > 0 && this.framesOfSound > 0;
        this.hearSound(fps, isGap ? LEARNT_FRAME : this.framesOfSound);

        const isSilent = levels.imm.every((loudness) => loudness < SILENT_LOUDNESS);
        this.silentSeconds = isSilent ? this.silentSeconds + elapsed : 0;
        this.framesOfSound += isSilent ? 0 : 1;

        const isPause = this.silentSeconds > PAUSE_SECONDS;
        if (isPause) // Or the sound would come back too loud, more so after every pause.
            levels.longAvg.set(this.loudnessBeforeSilence);

        this.easeSilentShare(isSilent, isPause, elapsed);
        this.mixInSilence(levels.val);
        this.mixInSilence(levels.att);
    }

    private easeSilentShare(isSilent: boolean, isPause: boolean, elapsed: number): void {
        if (isPause)
            this.silentShare += elapsed / EASE_TO_SILENCE_SECONDS;
        else if (!isSilent)
            this.silentShare -= elapsed / EASE_TO_SOUND_SECONDS;

        this.silentShare = Math.min(1, Math.max(0, this.silentShare));
    }

    private mixInSilence(bands: Float32Array): void {
        for (let band = 0; band < bands.length; ++band)
            bands[band] += (1 - bands[band]) * this.silentShare;
    }
}
