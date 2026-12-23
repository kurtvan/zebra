/*{
    "ISFVSN": "2",
    "DESCRIPTION": "Test generator: a dot circling, leaving trails in a persistent float buffer drawn at half size",
    "CREDIT": "Zebra tests",
    "CATEGORIES": ["Generator"],
    "INPUTS": [
        { "NAME": "fade", "TYPE": "float", "DEFAULT": 0.95, "MIN": 0.5, "MAX": 1.0 },
        { "NAME": "colour", "TYPE": "color", "DEFAULT": [0.2, 0.8, 1.0, 1.0] }
    ],
    "PASSES": [
        { "TARGET": "trails", "PERSISTENT": true, "FLOAT": true, "WIDTH": "$WIDTH/2", "HEIGHT": "$HEIGHT/2" },
        {}
    ]
}*/

void main()
{
    vec2 uv = isf_FragNormCoord;
    if (PASSINDEX == 0)
    {
        vec2 dot = 0.5 + 0.3 * vec2(cos(TIME * 2.0), sin(TIME * 2.0));
        float lit = smoothstep(0.05, 0.0, distance(uv, dot));
        vec4 before = FRAMEINDEX == 0 ? vec4(0.0) : IMG_NORM_PIXEL(trails, uv);
        gl_FragColor = max(before * fade, vec4(colour.rgb * lit, 1.0));
    }
    else
        gl_FragColor = vec4(IMG_NORM_PIXEL(trails, uv).rgb, 1.0);
}
