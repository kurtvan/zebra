/*{
    "ISFVSN": "2",
    "DESCRIPTION": "Mixes a second picture over the first by amount, alpha too",
    "INPUTS": [
        { "NAME": "inputImage", "TYPE": "image" },
        { "NAME": "blendImage", "TYPE": "image" },
        { "NAME": "amount", "TYPE": "float", "DEFAULT": 1.0, "MIN": 0.0, "MAX": 1.0 }
    ]
}*/

void main()
{
    gl_FragColor = mix(IMG_THIS_NORM_PIXEL(inputImage), IMG_THIS_NORM_PIXEL(blendImage), amount);
}
