// Real sound, started by a click: the visitor's mic (after the browser asks) or a track that
// comes with the page. Both feed an analyser the player reads each frame.

import { SAMPLE_COUNT, type SoundSource } from "./sound.ts";

/** Sound from an analyser node, read once a frame. */
class AnalysedSound implements SoundSource {
    readonly sampleRate: number;
    private readonly samples = new Uint8Array(SAMPLE_COUNT);

    constructor(private readonly analyser: AnalyserNode, readonly stop: () => void) {
        this.sampleRate = analyser.context.sampleRate;
    }

    readSamples(): Uint8Array {
        this.analyser.getByteTimeDomainData(this.samples);
        return this.samples;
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

function makeAnalyser(context: AudioContext): AnalyserNode {
    const analyser = context.createAnalyser();
    analyser.fftSize = SAMPLE_COUNT;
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

    const analyser = makeAnalyser(context);
    const source = context.createMediaStreamSource(stream);
    source.connect(analyser);

    const stopMic = () => {
        stream.getTracks().forEach((track) => track.stop());
        source.disconnect();
    };
    return new AnalysedSound(analyser, stopMic);
}

/** Plays an audio element through the speakers and listens to it. Call from a click. If it
 *  can't play, it is unhooked again, so a later call can try once more. */
export async function listenToTrack(track: HTMLAudioElement): Promise<SoundSource> {
    const context = openAudioContext();
    const analyser = makeAnalyser(context);

    const source = findTrackSource(context, track);
    source.connect(analyser);
    analyser.connect(context.destination);

    const stopTrack = () => {
        track.pause();
        source.disconnect(analyser);
        analyser.disconnect();
    };

    try {
        await track.play();
    } catch (error) {
        stopTrack();
        throw error;
    }
    return new AnalysedSound(analyser, stopTrack);
}
