// Types for the parts of Butterchurn (2.6.7) the player uses; the package ships none.

declare module "butterchurn" {
    export interface AudioLevels {
        timeByteArray: Uint8Array;
        timeByteArrayL: Uint8Array;
        timeByteArrayR: Uint8Array;
    }

    /** One of a preset's shaders, as compiled: its program, and a way to swap its code. */
    export interface PresetShader {
        shaderProgram: WebGLProgram;
        updateShader(code: string): void;
    }

    export interface ButterchurnVisualizer {
        renderer: {
            warpShader: PresetShader;
            compShader: PresetShader;
            /** The last frame drawn: the next frame warps it. */
            targetFrameBuffer: WebGLFramebuffer;
            texsizeX: number;
            texsizeY: number;
            /** The pictures a preset's own samplers read: getTexture("clouds2"). */
            image: { getTexture(name: string): WebGLTexture | null };
            // Read only by the debug overlay (debug/overlay.ts): the preset's own clock and ears.
            frameNum: number;
            time: number;
            fps: number;
            /** The preset's variables after its frame equations, as of the last frame. */
            presetEquationRunner: { mdVSFrame: Record<string, number> | null };
            /** bass, mid and treb: each band's loudness against its own long average. */
            audioLevels: {
                val: Float32Array; //!< bass, mid, treb.
                att: Float32Array; //!< bass_att, mid_att, treb_att.
                imm: Float32Array; //!< Each band's loudness in this frame.
                avg: Float32Array; //!< Short-term average of each band.
                longAvg: Float32Array; //!< Long-term average of each band.
                /** Hears this frame's spectrum: called by render() before the frame equations. */
                updateAudioLevels(fps: number, frame: number): void;
            } & Record<"bass" | "mid" | "treb" | "bass_att" | "mid_att" | "treb_att", number>;
        };
        loadPreset(preset: object, blendSeconds: number): void;
        setRendererSize(width: number, height: number): void;
        render(options: { elapsedTime: number; audioLevels: AudioLevels }): void;
    }

    export interface Butterchurn {
        createVisualizer(
            audio: AudioContext | null,
            canvas: HTMLCanvasElement,
            options: { width: number; height: number; pixelRatio: number },
        ): ButterchurnVisualizer;
    }

    const butterchurn: Butterchurn | { default: unknown };
    export default butterchurn;
}
