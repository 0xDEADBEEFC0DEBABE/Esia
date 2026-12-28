#version 330
#if defined(GL_EXT_control_flow_attributes)
#extension GL_EXT_control_flow_attributes : require
#define SPIRV_CROSS_FLATTEN [[flatten]]
#define SPIRV_CROSS_BRANCH [[dont_flatten]]
#define SPIRV_CROSS_UNROLL [[unroll]]
#define SPIRV_CROSS_LOOP [[dont_unroll]]
#else
#define SPIRV_CROSS_FLATTEN
#define SPIRV_CROSS_BRANCH
#define SPIRV_CROSS_UNROLL
#define SPIRV_CROSS_LOOP
#endif

layout(std140) uniform WgtFrame
{
    vec4 gXform;
    vec4 gTarget;
    vec4 gDisplay;
    vec4 gTime;
    vec4 gLevel[6];
    vec4 gText;
    vec4 gConv;
} _315;

layout(location = 0) in vec4 v_rect;
layout(location = 1) in vec4 v_packed;
out vec4 esia_v0;
out vec2 esia_v1;
flat out vec4 esia_v2;
flat out vec4 esia_v3;
flat out vec2 esia_v4;

void main()
{
    bool _696 = (uint(gl_VertexID) & 1u) != 0u;
    bool _700 = (uint(gl_VertexID) & 2u) != 0u;
    float _964 = floor(v_packed.z * 1.52587890625e-05);
    float _971 = floor((v_packed.z - (_964 * 65536.0)) * 0.00390625);
    vec4 _987 = vec4((v_packed.z - (_964 * 65536.0)) - (_971 * 256.0), _971, _964, v_packed.w) * vec4(0.0039215688593685626983642578125);
    vec2 _1302;
    vec2 _1306;
    vec4 _1310;
    vec2 _1317;
    vec4 _1318;
    SPIRV_CROSS_BRANCH
    if (v_packed.x < 0.0)
    {
        float _714 = (-1.0) - v_packed.x;
        float _717 = floor(_714 * 0.125);
        float _721 = floor(v_packed.w * 0.00390625);
        float _725 = _714 - (_717 * 8.0);
        vec4 _1249 = _987;
        _1249.w = (v_packed.w - (_721 * 256.0)) * 0.0039215688593685626983642578125;
        float _749 = max((2.0 * _315.gTarget.z) / max(abs(_315.gXform.x), 9.9999999747524270787835121154785e-07), (2.0 * _315.gTarget.w) / max(abs(_315.gXform.y), 9.9999999747524270787835121154785e-07));
        vec2 _1300;
        vec4 _1311;
        SPIRV_CROSS_BRANCH
        if (_725 > 4.5)
        {
            float _755 = floor(_717 * 0.03125);
            float _766 = v_packed.y + (_749 * 0.5);
            bool _773 = _725 > 5.5;
            float _781 = _766 * (1.0 + ((_717 - (_755 * 32.0)) * 0.0625));
            vec2 _1299;
            do
            {
                bool _1001 = _696 && (!_773);
                float _1006 = (_1001 ? _721 : _755) * 3.0517578125e-05;
                vec2 _1012 = vec2(1.0 - _1006, _1006);
                vec2 _1017 = vec2(1.0 - _1006, 2.0 - _1006);
                bvec2 _1018 = bvec2(_1006 <= 1.0);
                vec2 _1020 = normalize(vec2(_1018.x ? _1012.x : _1017.x, _1018.y ? _1012.y : _1017.y));
                vec2 _1036 = -_1020;
                bvec2 _1038 = bvec2(dot(_1020, vec2(v_rect.y - v_rect.w, v_rect.z - v_rect.x)) < 0.0);
                vec2 _1039 = vec2(_1038.x ? _1036.x : _1020.x, _1038.y ? _1036.y : _1020.y);
                bvec2 _1045 = bvec2(_1001);
                vec2 _1054 = vec2(_1045.x ? v_rect.zw.x : v_rect.xy.x, _1045.y ? v_rect.zw.y : v_rect.xy.y) + (_1039 * (_700 ? _781 : (-_781)));
                if (!(_773 && _696))
                {
                    _1299 = _1054;
                    break;
                }
                vec2 _1067 = vec2(_1039.y, -_1039.x);
                vec2 _1078 = -_1067;
                bvec2 _1080 = bvec2(dot(_1067, v_rect.xy - v_rect.zw) < 0.0);
                _1299 = _1054 + (vec2(_1080.x ? _1078.x : _1067.x, _1080.y ? _1078.y : _1067.y) * _766);
                break;
            } while(false);
            _1311 = vec4(max(v_packed.y - (_749 * 0.5), 0.0), _766, _721, 0.0);
            _1300 = _1299;
        }
        else
        {
            float _792 = floor(_717 * 0.0009765625);
            float _801 = _721 * 0.015625;
            float _803 = _792 * 0.015625;
            float _825 = (_725 > 3.5) ? 0.0 : (_749 + ((_725 - (2.0 * floor(_725 * 0.5))) * max(_801 * _803, 0.0)));
            vec2 _1301;
            if ((_725 >= 1.5) && (_725 < 3.5))
            {
                vec2 _836 = v_rect.zw - v_rect.xy;
                float _838 = length(_836);
                vec2 _844 = _836 / vec2(_838);
                bvec2 _845 = bvec2(_838 > 9.9999997473787516355514526367188e-05);
                vec2 _846 = vec2(_845.x ? _844.x : vec2(1.0, 0.0).x, _845.y ? _844.y : vec2(1.0, 0.0).y);
                float _856 = v_packed.y + _825;
                vec2 _863 = v_rect.zw + (_846 * _856);
                vec2 _869 = v_rect.xy - (_846 * _856);
                bvec2 _870 = bvec2(_696);
                _1301 = vec2(_870.x ? _863.x : _869.x, _870.y ? _863.y : _869.y) + (vec2(-_846.y, _846.x) * (_700 ? _856 : (-_856)));
            }
            else
            {
                _1301 = vec2(_696 ? (v_rect.z + _825) : (v_rect.x - _825), _700 ? (v_rect.w + _825) : (v_rect.y - _825));
            }
            _1311 = vec4(v_packed.y, (_717 - (_792 * 1024.0)) * 0.000977517105638980865478515625, _801, _803);
            _1300 = _1301;
        }
        _1318 = _1249;
        _1317 = _1300;
        _1310 = _1311;
        _1306 = vec2(_725, _749);
        _1302 = _1300;
    }
    else
    {
        vec2 _1309;
        vec4 _1324;
        SPIRV_CROSS_BRANCH
        if (v_packed.w > 255.5)
        {
            vec4 _1275 = _987;
            _1275.w = (v_packed.w - 256.0) * 0.0039215688593685626983642578125;
            _1324 = _1275;
            _1309 = vec2(-2.0, 0.0);
        }
        else
        {
            _1324 = _987;
            _1309 = vec2(-1.0, 0.0);
        }
        vec2 _1297;
        do
        {
            if (v_packed.x >= 16777216.0)
            {
                float _1124 = (v_packed.x - 16777216.0) * 0.5;
                vec2 _1128 = vec2(4096.0, _1124);
                vec2 _1131 = vec2(_1124 - 4097.0, 4096.0);
                bvec2 _1132 = bvec2(_1124 <= 4096.0);
                _1297 = vec2(_1132.x ? _1128.x : _1131.x, _1132.y ? _1128.y : _1131.y);
                break;
            }
            float _1137 = floor(v_packed.x * 0.000244140625);
            _1297 = vec2(v_packed.x - (_1137 * 4096.0), _1137);
            break;
        } while(false);
        vec2 _1298;
        do
        {
            if (v_packed.y >= 16777216.0)
            {
                float _1158 = (v_packed.y - 16777216.0) * 0.5;
                vec2 _1162 = vec2(4096.0, _1158);
                vec2 _1165 = vec2(_1158 - 4097.0, 4096.0);
                bvec2 _1166 = bvec2(_1158 <= 4096.0);
                _1298 = vec2(_1166.x ? _1162.x : _1165.x, _1166.y ? _1162.y : _1165.y);
                break;
            }
            float _1171 = floor(v_packed.y * 0.000244140625);
            _1298 = vec2(v_packed.y - (_1171 * 4096.0), _1171);
            break;
        } while(false);
        _1318 = _1324;
        _1317 = (_1297 + vec2(_696 ? _1298.x : 0.0, _700 ? _1298.y : 0.0)) * vec2(0.000244140625);
        _1310 = vec4(0.0);
        _1306 = _1309;
        _1302 = vec2(_696 ? v_rect.z : v_rect.x, _700 ? v_rect.w : v_rect.y);
    }
    gl_Position = vec4((_1302 * _315.gXform.xy) + _315.gXform.zw, 0.0, 1.0);
    esia_v0 = _1318;
    esia_v1 = _1317;
    esia_v2 = v_rect;
    esia_v3 = _1310;
    esia_v4 = _1306;
}

