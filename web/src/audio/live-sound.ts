// Real sound, started by a click: the visitor's mic (after the browser asks) or a track that
// comes with the page. Both feed an analyser the player reads each frame.

import { SAMPLE_COUNT, type SoundSource } from "./sound.ts";

/** Sound from an analyser node, read once a frame. */
class AnalysedSound implements SoundSource {
    private readonly samples = new Uint8Array(SAMPLE_COUNT);

    constructor(private readonly analyser: AnalyserNode) {}

    readSamples(): Uint8Array {
        this.analyser.getByteTimeDomainData(this.samples);
        return this.samples;
    }
}

let sharedContext: AudioContext | undefined;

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

/** Listens to the visitor's mic. Rejects if they say no. The mic is never played back. */
export async function listenToMic(): Promise<SoundSource> {
    const context = openAudioContext();
    const stream = await navigator.mediaDevices.getUserMedia({ audio: true });

    const analyser = makeAnalyser(context);
    context.createMediaStreamSource(stream).connect(analyser);

    return new AnalysedSound(analyser);
}

/** Plays an audio element through the speakers and listens to it. Call from a click. */
export async function listenToTrack(track: HTMLAudioElement): Promise<SoundSource> {
    const context = openAudioContext();
    const analyser = makeAnalyser(context);

    const source = context.createMediaElementSource(track);
    source.connect(analyser);
    analyser.connect(context.destination);

    await track.play();
    return new AnalysedSound(analyser);
}
