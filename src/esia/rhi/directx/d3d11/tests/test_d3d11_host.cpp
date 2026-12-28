// Direct3D 11 host integration: a host render target view wrapped (an sRGB view of typeless storage: sampleable
// through its raw view), cached per view, drawn into, read back; the host's pipeline state restored after a frame.
#include "esia/rhi/d3d11.hpp"
#include "d3d_util.hpp"
#include "esia_test.hpp"
#include <d3d11_1.h>

using namespace esia;
using esia::rhi::d3d::ComPtr;

ESIA_TEST(D3D11Host, WrapDrawRestore)
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    const bool warp = rhi::d3d::UseWarpFromEnvironment();
    const auto driver = warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE;
    if (FAILED(D3D11CreateDevice(nullptr, driver, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &ctx)))
    {
        ESIA_CHECK(!warp);   // CI explicitly requests WARP, so its absence is a failure
        std::printf("  skipped: no D3D11 device\n");
        return;
    }
    auto dev = rhi::d3d11::CreateDevice(device.Get(), ctx.Get(), true);
    ESIA_CHECK(dev != nullptr);
    if (!dev)
        return;

    D3D11_TEXTURE2D_DESC td = {};
    td.Width = 32;
    td.Height = 16;
    td.MipLevels = td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS;
    td.SampleDesc.Count = 1;
    td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> tex;
    ESIA_CHECK(SUCCEEDED(device->CreateTexture2D(&td, nullptr, &tex)));
    D3D11_RENDER_TARGET_VIEW_DESC rv = {};
    rv.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    rv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
    ComPtr<ID3D11RenderTargetView> rtv;
    ESIA_CHECK(SUCCEEDED(device->CreateRenderTargetView(tex.Get(), &rv, &rtv)));

    const rhi::Texture t = rhi::d3d11::WrapRenderTarget(*dev, rtv.Get());
    ESIA_CHECK((bool)t);
    ESIA_CHECK(rhi::d3d11::WrapRenderTarget(*dev, rtv.Get()) == t);   // cached per view
    const rhi::TextureDesc d = dev->GetTextureDesc(t);
    ESIA_CHECK(d.width == 32 && d.height == 16 && d.format == rhi::Format::RGBA8_SRGB);
    ESIA_CHECK((d.usage & rhi::TextureUsage_Sampled) && (d.usage & rhi::TextureUsage_RenderTarget));

    // host state that must survive the frame
    const D3D11_VIEWPORT hostVp = {3.0f, 4.0f, 5.0f, 6.0f, 0.0f, 1.0f};
    ctx->RSSetViewports(1, &hostVp);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);

    // The destination is bound as a host input both inside and outside Esia's texture slots.
    D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    sv.Texture2D.MipLevels = 1;
    ComPtr<ID3D11ShaderResourceView> srv;
    ESIA_CHECK(SUCCEEDED(device->CreateShaderResourceView(tex.Get(), &sv, &srv)));
    if (!srv)
        return;
    ctx->PSSetShaderResources(7, 1, srv.GetAddressOf());
    ctx->PSSetShaderResources(8, 1, srv.GetAddressOf());
    ctx->VSSetShaderResources(8, 1, srv.GetAddressOf());
    ctx->GSSetShaderResources(0, 1, srv.GetAddressOf());
    ctx->HSSetShaderResources(1, 1, srv.GetAddressOf());
    ctx->DSSetShaderResources(127, 1, srv.GetAddressOf());
    ctx->CSSetShaderResources(127, 1, srv.GetAddressOf());
    auto checkInputs = [&](ID3D11ShaderResourceView* expected) {
        auto check = [&](auto get, UINT slot) {
            ComPtr<ID3D11ShaderResourceView> view;
            (ctx.Get()->*get)(slot, 1, &view);
            ESIA_CHECK(view.Get() == expected);
        };
        check(&ID3D11DeviceContext::PSGetShaderResources, 7);
        check(&ID3D11DeviceContext::PSGetShaderResources, 8);
        check(&ID3D11DeviceContext::VSGetShaderResources, 8);
        check(&ID3D11DeviceContext::GSGetShaderResources, 0);
        check(&ID3D11DeviceContext::HSGetShaderResources, 1);
        check(&ID3D11DeviceContext::DSGetShaderResources, 127);
        check(&ID3D11DeviceContext::CSGetShaderResources, 127);
    };

    ComPtr<ID3D11DeviceContext1> ranged;
    D3D11_FEATURE_DATA_D3D11_OPTIONS options{};
    const bool subranges = SUCCEEDED(device->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS, &options, sizeof(options))) &&
                           options.ConstantBufferOffsetting && SUCCEEDED(ctx.As(ranged));
    ComPtr<ID3D11Buffer> buffer;
    if (subranges)
    {
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = 2048;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        ESIA_CHECK(SUCCEEDED(device->CreateBuffer(&bd, nullptr, &buffer)));
        if (!buffer)
            return;
        const UINT vsFirst = 16, psFirst = 48, count = 16;
        ranged->VSSetConstantBuffers1(0, 1, buffer.GetAddressOf(), &vsFirst, &count);
        ranged->PSSetConstantBuffers1(2, 1, buffer.GetAddressOf(), &psFirst, &count);
        ranged->PSSetConstantBuffers1(3, 1, buffer.GetAddressOf(), &psFirst, &count);   // untouched by Esia
    }
    auto checkRanges = [&] {
        if (!subranges)
            return;
        UINT start = 0, count = 0;
        ComPtr<ID3D11Buffer> read;
        ranged->VSGetConstantBuffers1(0, 1, &read, &start, &count);
        ESIA_CHECK(read.Get() == buffer.Get() && start == 16 && count == 16);
        for (UINT slot : {2u, 3u})
        {
            ranged->PSGetConstantBuffers1(slot, 1, &read, &start, &count);
            ESIA_CHECK(read.Get() == buffer.Get() && start == 48 && count == 16);
        }
    };

    rhi::FrameDesc fd;
    ESIA_CHECK(dev->BeginFrame(fd));
    dev->EndFrame();
    checkInputs(srv.Get());
    checkRanges();

    ESIA_CHECK(dev->BeginFrame(fd));
    rhi::PassDesc p;
    p.target = t;
    p.load = rhi::LoadOp::Clear;
    p.clearColor[0] = 0.5f;   // stored value: 128 through the sRGB view
    p.clearColor[3] = 1.0f;
    dev->BeginPass(p);
    checkInputs(nullptr);
    ESIA_CHECK(dev->NativeRenderState() == ctx.Get());
    dev->EndPass();
    dev->EndFrame();
    checkInputs(srv.Get());
    checkRanges();

    UINT n = 1;
    D3D11_VIEWPORT vp = {};
    ctx->RSGetViewports(&n, &vp);
    ESIA_CHECK(n == 1 && vp.TopLeftX == 3.0f && vp.Width == 5.0f);
    D3D11_PRIMITIVE_TOPOLOGY topo;
    ctx->IAGetPrimitiveTopology(&topo);
    ESIA_CHECK(topo == D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);

    std::vector<std::uint8_t> px;
    ESIA_CHECK(dev->ReadPixels(t, rhi::IRect{31, 15, 32, 16}, px) && px.size() == 4);
    if (px.size() == 4)
        ESIA_CHECK(std::abs(px[0] - 128) <= 1 && px[1] == 0 && px[3] == 255);
    ctx->ClearState();
    ESIA_CHECK(dev->BeginFrame(fd));
    dev->BeginPass(p);
    dev->EndPass();
    dev->EndFrame();
    checkInputs(nullptr);   // no stale references from the previous frame
    dev->DestroyTexture(t);
}
