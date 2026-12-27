#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct gFxData
{
    float4 _data[1];
};

struct WgtFrame
{
    float4 gXform;
    float4 gTarget;
    float4 gDisplay;
    float4 gTime;
    float4 gLevel[6];
    float4 gText;
    float4 gConv;
};

struct WgtDraw
{
    float4 gFade;
    float4 gDrawInfo;
};

struct esia_main_out
{
    float4 _entryPointOutput_col [[user(locn0)]];
    float2 _entryPointOutput_uv [[user(locn1)]];
    float4 _entryPointOutput_shapeRect [[user(locn2)]];
    float4 _entryPointOutput_shape [[user(locn3)]];
    float2 _entryPointOutput_kind [[user(locn4)]];
    float4 gl_Position [[position]];
};

vertex esia_main_out esia_main(constant WgtFrame& _62 [[buffer(0)]], constant WgtDraw& _283 [[buffer(2)]], const device gFxData& gFxData_1 [[buffer(10)]], uint gl_VertexIndex [[vertex_id]], uint gl_InstanceIndex [[instance_id]])
{
    esia_main_out out = {};
    uint _728 = gl_InstanceIndex + uint(_283.gDrawInfo.x);
    uint _1003 = uint(_62.gConv.w) + (_728 * 2u);
    uint _1017 = (uint(_62.gConv.w) + (_728 * 2u)) + 1u;
    bool _736 = (gl_VertexIndex & 1u) != 0u;
    bool _740 = (gl_VertexIndex & 2u) != 0u;
    float _1028 = floor(gFxData_1._data[_1017].z * 1.52587890625e-05);
    float _1035 = floor((gFxData_1._data[_1017].z - (_1028 * 65536.0)) * 0.00390625);
    float4 _1051 = float4((gFxData_1._data[_1017].z - (_1028 * 65536.0)) - (_1035 * 256.0), _1035, _1028, gFxData_1._data[_1017].w) * float4(0.0039215688593685626983642578125);
    float2 _1362;
    float2 _1366;
    float4 _1370;
    float2 _1377;
    float4 _1378;
    if (gFxData_1._data[_1017].x < 0.0)
    {
        float _754 = (-1.0) - gFxData_1._data[_1017].x;
        float _757 = floor(_754 * 0.125);
        float _761 = floor(gFxData_1._data[_1017].w * 0.00390625);
        float _765 = _754 - (_757 * 8.0);
        float4 _1309 = _1051;
        _1309.w = (gFxData_1._data[_1017].w - (_761 * 256.0)) * 0.0039215688593685626983642578125;
        float _789 = fast::max((2.0 * _62.gTarget.z) / fast::max(abs(_62.gXform.x), 9.9999999747524270787835121154785e-07), (2.0 * _62.gTarget.w) / fast::max(abs(_62.gXform.y), 9.9999999747524270787835121154785e-07));
        float2 _1360;
        float4 _1371;
        if (_765 > 4.5)
        {
            float _795 = floor(_757 * 0.03125);
            float _806 = gFxData_1._data[_1017].y + (_789 * 0.5);
            bool _813 = _765 > 5.5;
            float _821 = _806 * (1.0 + ((_757 - (_795 * 32.0)) * 0.0625));
            float2 _1359;
            do
            {
                bool _1065 = _736 && (!_813);
                float _1070 = (_1065 ? _761 : _795) * 3.0517578125e-05;
                float2 _1084 = fast::normalize(select(float2(1.0 - _1070, 2.0 - _1070), float2(1.0 - _1070, _1070), bool2(_1070 <= 1.0)));
                float2 _1103 = select(_1084, -_1084, bool2(dot(_1084, float2(gFxData_1._data[_1003].y - gFxData_1._data[_1003].w, gFxData_1._data[_1003].z - gFxData_1._data[_1003].x)) < 0.0));
                float2 _1118 = select(gFxData_1._data[_1003].xy, gFxData_1._data[_1003].zw, bool2(_1065)) + (_1103 * (_740 ? _821 : (-_821)));
                if (!(_813 && _736))
                {
                    _1359 = _1118;
                    break;
                }
                float2 _1131 = float2(_1103.y, -_1103.x);
                _1359 = _1118 + (select(_1131, -_1131, bool2(dot(_1131, gFxData_1._data[_1003].xy - gFxData_1._data[_1003].zw) < 0.0)) * _806);
                break;
            } while(false);
            _1371 = float4(fast::max(gFxData_1._data[_1017].y - (_789 * 0.5), 0.0), _806, _761, 0.0);
            _1360 = _1359;
        }
        else
        {
            float _832 = floor(_757 * 0.0009765625);
            float _841 = _761 * 0.015625;
            float _843 = _832 * 0.015625;
            float _865 = (_765 > 3.5) ? 0.0 : (_789 + ((_765 - (2.0 * floor(_765 * 0.5))) * fast::max(_841 * _843, 0.0)));
            float2 _1361;
            if ((_765 >= 1.5) && (_765 < 3.5))
            {
                float2 _876 = gFxData_1._data[_1003].zw - gFxData_1._data[_1003].xy;
                float _878 = length(_876);
                float2 _886 = select(float2(1.0, 0.0), _876 / float2(_878), bool2(_878 > 9.9999997473787516355514526367188e-05));
                float _896 = gFxData_1._data[_1017].y + _865;
                _1361 = select(gFxData_1._data[_1003].xy - (_886 * _896), gFxData_1._data[_1003].zw + (_886 * _896), bool2(_736)) + (float2(-_886.y, _886.x) * (_740 ? _896 : (-_896)));
            }
            else
            {
                _1361 = float2(_736 ? (gFxData_1._data[_1003].z + _865) : (gFxData_1._data[_1003].x - _865), _740 ? (gFxData_1._data[_1003].w + _865) : (gFxData_1._data[_1003].y - _865));
            }
            _1371 = float4(gFxData_1._data[_1017].y, (_757 - (_832 * 1024.0)) * 0.000977517105638980865478515625, _841, _843);
            _1360 = _1361;
        }
        _1378 = _1309;
        _1377 = _1360;
        _1370 = _1371;
        _1366 = float2(_765, _789);
        _1362 = _1360;
    }
    else
    {
        float2 _1369;
        float4 _1384;
        if (gFxData_1._data[_1017].w > 255.5)
        {
            float4 _1335 = _1051;
            _1335.w = (gFxData_1._data[_1017].w - 256.0) * 0.0039215688593685626983642578125;
            _1384 = _1335;
            _1369 = float2(-2.0, 0.0);
        }
        else
        {
            _1384 = _1051;
            _1369 = float2(-1.0, 0.0);
        }
        float2 _1357;
        do
        {
            if (gFxData_1._data[_1017].x >= 16777216.0)
            {
                float _1188 = (gFxData_1._data[_1017].x - 16777216.0) * 0.5;
                _1357 = select(float2(_1188 - 4097.0, 4096.0), float2(4096.0, _1188), bool2(_1188 <= 4096.0));
                break;
            }
            float _1201 = floor(gFxData_1._data[_1017].x * 0.000244140625);
            _1357 = float2(gFxData_1._data[_1017].x - (_1201 * 4096.0), _1201);
            break;
        } while(false);
        float2 _1358;
        do
        {
            if (gFxData_1._data[_1017].y >= 16777216.0)
            {
                float _1222 = (gFxData_1._data[_1017].y - 16777216.0) * 0.5;
                _1358 = select(float2(_1222 - 4097.0, 4096.0), float2(4096.0, _1222), bool2(_1222 <= 4096.0));
                break;
            }
            float _1235 = floor(gFxData_1._data[_1017].y * 0.000244140625);
            _1358 = float2(gFxData_1._data[_1017].y - (_1235 * 4096.0), _1235);
            break;
        } while(false);
        _1378 = _1384;
        _1377 = (_1357 + float2(_736 ? _1358.x : 0.0, _740 ? _1358.y : 0.0)) * float2(0.000244140625);
        _1370 = float4(0.0);
        _1366 = _1369;
        _1362 = float2(_736 ? gFxData_1._data[_1003].z : gFxData_1._data[_1003].x, _740 ? gFxData_1._data[_1003].w : gFxData_1._data[_1003].y);
    }
    out.gl_Position = float4((_1362 * _62.gXform.xy) + _62.gXform.zw, 0.0, 1.0);
    out._entryPointOutput_col = _1378;
    out._entryPointOutput_uv = _1377;
    out._entryPointOutput_shapeRect = gFxData_1._data[_1003];
    out._entryPointOutput_shape = _1370;
    out._entryPointOutput_kind = _1366;
    return out;
}

