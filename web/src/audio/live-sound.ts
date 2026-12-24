// Real sound, started by a click: the visitor's mic (after the browser asks) or a track that
// comes with the page. Both feed two analysers the player reads each frame: a short 8-bit one
// for the preset, and a long float one for the Envelopes.

import { LONGEST_FRAME_SAMPLES, SAMPLE_COUNT, type SoundSource } from "./sound.ts";

/** Sound from an audio node, read once a frame through its analysers. */
class AnalysedSound implements SoundSource {
    readonly sampleRate: number;
    private readonly samples = new Uint8Array(SAMPLE_COUNT);
    private readonly floats = new Float32Array(LONGEST_FRAME_SAMPLES);
    private readonly forPreset: AnalyserNode;
    private readonly forEnvelopes: AnalyserNode;

    /** Listens to `source`; `release` lets go of what's behind it when the sound is swapped. */
    constructor(private readonly source: AudioNode, private readonly release: () => void) {
        this.sampleRate = source.context.sampleRate;
        this.forPreset = makeAnalyser(source.context, SAMPLE_COUNT);
        this.forEnvelopes = makeAnalyser(source.context, LONGEST_FRAME_SAMPLES);
        source.connect(this.forPreset);
        source.connect(this.forEnvelopes);
    }

    readSamples(): Uint8Array {
        this.forPreset.getByteTimeDomainData(this.samples);
        return this.samples;
    }

    readFloats(_seconds: number, count: number): Float32Array {
        this.forEnvelopes.getFloatTimeDomainData(this.floats);
        return this.floats.subarray(Math.max(0, LONGEST_FRAME_SAMPLES - count));
    }

    stop(): void {
        this.source.disconnect(this.forPreset);
        this.source.disconnect(this.forEnvelopes);
        this.release();
    }
}

let sharedContext: AudioContext | undefined;

/** An element can have only one source node, ever: made once and reused on every retry. */
const trackSources = new WeakMap<HTMLMediaElement, MediaElementAudioSourceNode>();

/** One audio context for the page, made on the first click so the browser lets it run. */
function openAudioContext(): AudioContext {
    sharedContext ??= new AudioContext();
    void sharedContext.resume();
    return sharedContext;
}

function makeAnalyser(context: BaseAudioContext, size: number): AnalyserNode {
    const analyser = context.createAnalyser();
    analyser.fftSize = size;
    analyser.smoothingTimeConstant = 0;
    return analyser;
}

function findTrackSource(context: AudioContext, track: HTMLMediaElement): MediaElementAudioSourceNode {
    const source = trackSources.get(track) ?? context.createMediaElementSource(track);
    trackSources.set(track, source);
    return source;
}

/** Listens to the visitor's mic. Rejects if they say no. The mic is never played back, and
 *  `stop()` closes it, so the browser stops showing it as recording. */
export async function listenToMic(): Promise<SoundSource> {
    const context = openAudioContext();
    const stream = await navigator.mediaDevices.getUserMedia({ audio: true });
    const source = context.createMediaStreamSource(stream);

    const closeMic = () => stream.getTracks().forEach((track) => track.stop());
    return new AnalysedSound(source, closeMic);
}

/** Plays an audio element through the speakers and listens to it. Call from a click. If it
 *  can't play, it is unhooked again, so a later call can try once more. */
export async function listenToTrack(track: HTMLAudioElement): Promise<SoundSource> {
    const context = openAudioContext();
    const source = findTrackSource(context, track);
    source.connect(context.destination);

    const stopTrack = () => {
        track.pause();
        source.disconnect(context.destination);
    };
    const sound = new AnalysedSound(source, stopTrack);

    try {
        await track.play();
    } catch (error) {
        sound.stop();
        throw error;
    }
    return sound;
}
