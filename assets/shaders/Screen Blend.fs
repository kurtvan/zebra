/*{
    "CATEGORIES": ["Composite"],
    "DESCRIPTION": "Screens the second picture over the first: its bright parts lighten, its black leaves the first unchanged.",
    "INPUTS": [
        { "NAME": "inputImage", "TYPE": "image" },
        { "NAME": "blendImage", "LABEL": "Blend", "TYPE": "image" },
        { "NAME": "amount", "LABEL": "Amount", "TYPE": "float", "DEFAULT": 1.0, "MIN": 0.0, "MAX": 1.0 }
    ],
    "ISFVSN": "2"
}*/

void main() {
    vec4 base = IMG_THIS_NORM_PIXEL(inputImage);
    vec3 blend = IMG_THIS_NORM_PIXEL(blendImage).rgb;
    vec3 screened = 1.0 - (1.0 - base.rgb) * (1.0 - blend);
    gl_FragColor = vec4(mix(base.rgb, screened, amount), base.a);
}
