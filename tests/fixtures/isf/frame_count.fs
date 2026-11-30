/*{
    "ISFVSN": "2",
    "DESCRIPTION": "A generator showing how far it has run: FRAMEINDEX x 16 in red, TIME (up to a second) in green",
    "CREDIT": "Zebra tests",
    "CATEGORIES": ["Generator"],
    "INPUTS": []
}*/

void main()
{
    gl_FragColor = vec4(float(FRAMEINDEX) * 16.0 / 255.0, clamp(TIME, 0.0, 1.0), 0.0, 1.0);
}
