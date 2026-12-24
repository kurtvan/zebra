/*{
    "ISFVSN": "2",
    "DESCRIPTION": "Mixes a second picture over the first by amount, alpha too",
    "CREDIT": "Zebra tests",
    "CATEGORIES": ["Composite"],
    "INPUTS": [
        { "NAME": "inputImage", "TYPE": "image" },
        { "NAME": "blendImage", "TYPE": "image" },
        { "NAME": "amount", "LABEL": "Amount", "TYPE": "float", "DEFAULT": 1.0, "MIN": 0.0, "MAX": 1.0 }
    ]
}*/

void main()
{
    vec4 first = IMG_THIS_NORM_PIXEL(inputImage);
    vec4 second = IMG_THIS_NORM_PIXEL(blendImage);
    gl_FragColor = mix(first, second, amount);
}
