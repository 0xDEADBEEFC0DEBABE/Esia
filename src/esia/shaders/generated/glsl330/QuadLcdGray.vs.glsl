#version 330

layout(std140) uniform WgtFrame
{
    vec4 gXform;
    vec4 gTarget;
    vec4 gDisplay;
    vec4 gTime;
    vec4 gLevel[6];
    vec4 gText;
    vec4 gConv;
} _178;

layout(location = 0) in vec4 v_rect;
layout(location = 1) in vec4 v_packed;
out vec4 esia_v0;
out vec2 esia_v1;

void main()
{
    bool _282 = (uint(gl_VertexID) & 1u) != 0u;
    bool _286 = (uint(gl_VertexID) & 2u) != 0u;
    float _330 = floor(v_packed.z * 1.52587890625e-05);
    float _337 = floor((v_packed.z - (_330 * 65536.0)) * 0.00390625);
    vec2 _503;
    do
    {
        if (v_packed.x >= 16777216.0)
        {
            float _391 = (v_packed.x - 16777216.0) * 0.5;
            vec2 _395 = vec2(4096.0, _391);
            vec2 _398 = vec2(_391 - 4097.0, 4096.0);
            bvec2 _399 = bvec2(_391 <= 4096.0);
            _503 = vec2(_399.x ? _395.x : _398.x, _399.y ? _395.y : _398.y);
            break;
        }
        float _404 = floor(v_packed.x * 0.000244140625);
        _503 = vec2(v_packed.x - (_404 * 4096.0), _404);
        break;
    } while(false);
    vec2 _504;
    do
    {
        if (v_packed.y >= 16777216.0)
        {
            float _425 = (v_packed.y - 16777216.0) * 0.5;
            vec2 _429 = vec2(4096.0, _425);
            vec2 _432 = vec2(_425 - 4097.0, 4096.0);
            bvec2 _433 = bvec2(_425 <= 4096.0);
            _504 = vec2(_433.x ? _429.x : _432.x, _433.y ? _429.y : _432.y);
            break;
        }
        float _438 = floor(v_packed.y * 0.000244140625);
        _504 = vec2(v_packed.y - (_438 * 4096.0), _438);
        break;
    } while(false);
    gl_Position = vec4((vec2(_282 ? v_rect.z : v_rect.x, _286 ? v_rect.w : v_rect.y) * _178.gXform.xy) + _178.gXform.zw, 0.0, 1.0);
    esia_v0 = vec4((v_packed.z - (_330 * 65536.0)) - (_337 * 256.0), _337, _330, v_packed.w) * vec4(0.0039215688593685626983642578125);
    esia_v1 = (_503 + vec2(_282 ? _504.x : 0.0, _286 ? _504.y : 0.0)) * vec2(0.000244140625);
}

