/*{
    "CATEGORIES": ["Geometry Adjustment"],
    "DESCRIPTION": "Places a picture at a corner of the frame, at a width and margin that follow the frame, black elsewhere. Give it the picture's own width / height as Picture aspect, and set the Image node to Fit.",
    "INPUTS": [
        { "NAME": "inputImage", "TYPE": "image" },
        { "NAME": "pictureAspect", "LABEL": "Picture aspect", "TYPE": "float", "DEFAULT": 1.0, "MIN": 0.1, "MAX": 10.0 },
        { "NAME": "width", "LABEL": "Width", "TYPE": "float", "DEFAULT": 0.4, "MIN": 0.0, "MAX": 1.0 },
        { "NAME": "anchorX", "LABEL": "Left to right", "TYPE": "float", "DEFAULT": 1.0, "MIN": 0.0, "MAX": 1.0 },
        { "NAME": "anchorY", "LABEL": "Bottom to top", "TYPE": "float", "DEFAULT": 0.0, "MIN": 0.0, "MAX": 1.0 },
        { "NAME": "marginX", "LABEL": "Side margin", "TYPE": "float", "DEFAULT": 0.04, "MIN": 0.0, "MAX": 0.5 },
        { "NAME": "marginY", "LABEL": "Top/bottom margin", "TYPE": "float", "DEFAULT": 0.04, "MIN": 0.0, "MAX": 0.5 }
    ],
    "ISFVSN": "2"
}*/

void main() {
    vec2 frame = RENDERSIZE;
    float frameAspect = frame.x / frame.y;

    // Where the Image node's Fit put the picture: centred, touching two edges.
    vec2 fitted = pictureAspect > frameAspect ? vec2(1.0, frameAspect / pictureAspect)
                                              : vec2(pictureAspect / frameAspect, 1.0);

    // Where it goes instead, in pixels. Width and both margins are fractions of the frame's
    // width, so a page can set them from CSS pixels whatever the frame's shape.
    vec2 size = vec2(width * frame.x, width * frame.x / pictureAspect);
    vec2 gap = vec2(marginX, marginY) * frame.x;
    vec2 origin = mix(gap, frame - size - gap, vec2(anchorX, anchorY));

    vec2 local = (isf_FragNormCoord * frame - origin) / size;
    if (any(lessThan(local, vec2(0.0))) || any(greaterThan(local, vec2(1.0)))) {
        gl_FragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    gl_FragColor = IMG_NORM_PIXEL(inputImage, 0.5 - fitted * 0.5 + local * fitted);
}
