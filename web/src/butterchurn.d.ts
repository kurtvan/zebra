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
