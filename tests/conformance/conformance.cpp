// Esia conformance suite - renders every scene (scenes.cpp) with the RHI backends built into this binary and
// compares the result with the goldens (docs/backends/README.md, "Conformance suite").
//
//   esia_conformance [--backend NAME]... [--scene NAME]... [--golden DIR] [--out DIR] [--frames N] [--update] [--strict] [--list]
//
// Backends with readback (Caps::readback) render into a headless target, read it back and compare it with
// <golden>/<scene>.png within the scene's tolerance; scenes with Scene::checkCopy then also copy a region of the
// target to another position and compare the copy. The null backend cannot draw: its recorded command stream is
// compared with <golden>/null/<scene>.log line by line, and every RHI contract violation it detected fails the
// scene - that is how the renderer and the scenes are tested without a GPU. A scene also fails when the device
// reports API validation messages (Device::ValidationErrors) after all that, or when its host callbacks did not run
// as often as the scene says.
//
// --frames N (drawing backends): N - 1 frames of loud content (BuildPoisonFrame) on the same device and renderer
// first, then a cleared target and the scene's frame. Undefined or stale surfaces that a fresh device happens to
// hold as zeros (llvmpipe) then show. The null backend's goldens are single frames: it ignores --frames.
// --update writes the goldens from this run instead of comparing (images: only for scenes that own theirs).
// A missing golden is reported as NO GOLDEN and fails only with --strict.
// --out writes every rendered image (and, on a mismatch, <scene>.diff.png) or command log for inspection.
// A scene with Scene::sameAs is also compared with that scene's image, drawn before it on the same backend.
//
// Exit code: 1 when a scene failed (or nothing ran), else 77 when every scene was skipped - no device for the backend
// on this machine; CTest reports that as skipped (SKIP_RETURN_CODE), not passed - else 0.
#include "esia/render/painter.hpp"
#include "esia/render/renderer.hpp"
#include "esia/rhi/backend_registry.hpp"
#include "esia/rhi/null_device.hpp"
#include "image.hpp"
#include "scenes.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#if defined(ESIA_TEST_WARP_DLL)
#include <windows.h>
#endif

namespace fs = std::filesystem;
using namespace esia;
using namespace esia::conformance;

namespace
{
    struct Options
    {
        std::vector<std::string> backends, scenes;
        std::string golden, out;
        int frames = 1;
        bool update = false, strict = false, list = false;
    };

    enum class Result { Pass, Fail, Skip, NoGolden, Updated };

    const char* ResultName(Result r)
    {
        switch (r)
        {
        case Result::Pass: return "PASS";
        case Result::Fail: return "FAIL";
        case Result::Skip: return "SKIP";
        case Result::NoGolden: return "NO GOLDEN";
        case Result::Updated: return "UPDATED";
        }
        return "?";
    }

    bool ReadLines(const fs::path& path, std::vector<std::string>& lines)
    {
        std::ifstream in(path);
        if (!in)
            return false;
        lines.clear();
        std::string l;
        while (std::getline(in, l))
            lines.push_back(l);
        return true;
    }

    bool WriteLines(const fs::path& path, const std::vector<std::string>& lines)
    {
        fs::create_directories(path.parent_path());
        std::ofstream out(path, std::ios::binary);
        for (const std::string& l : lines)
            out << l << '\n';
        return (bool)out;
    }

    // The null backend: command stream against its golden log, and no contract violation.
    Result CheckLog(const Options& o, const Scene& scene, const rhi::NullDevice& dev, std::string& detail)
    {
        const std::vector<std::string>& log = dev.Log();
        if (!o.out.empty())
            WriteLines(fs::path(o.out) / "null" / (std::string(scene.name) + ".log"), log);
        if (!dev.Errors().empty())
        {
            detail = std::to_string(dev.Errors().size()) + " RHI contract violation(s), first: " + dev.Errors()[0];
            return Result::Fail;
        }
        const fs::path golden = fs::path(o.golden) / "null" / (std::string(scene.name) + ".log");
        if (o.update)
            return WriteLines(golden, log) ? Result::Updated : Result::Fail;
        std::vector<std::string> want;
        if (!ReadLines(golden, want))
        {
            detail = golden.string();
            return Result::NoGolden;
        }
        for (std::size_t i = 0; i < std::max(want.size(), log.size()); ++i)
        {
            const std::string a = i < log.size() ? log[i] : "<end>", b = i < want.size() ? want[i] : "<end>";
            if (a != b)
            {
                detail = "line " + std::to_string(i + 1) + ": got '" + a + "', golden '" + b + "'";
                return Result::Fail;
            }
        }
        detail = std::to_string(log.size()) + " commands";
        return Result::Pass;
    }

    // A drawing backend: pixels against the golden image, within the scene's tolerance.
    Result CheckImage(const Options& o, const std::string& backend, const Scene& scene, const testkit::Image& image, std::string& detail)
    {
        const fs::path outDir = o.out.empty() ? fs::path() : fs::path(o.out) / backend;
        if (!o.out.empty())
        {
            fs::create_directories(outDir);
            testkit::WritePng((outDir / (std::string(scene.name) + ".png")).string(), image);
        }
        const std::string goldenName = scene.golden ? scene.golden : scene.name;
        const fs::path golden = fs::path(o.golden) / (goldenName + ".png");
        if (o.update && !scene.golden)
        {
            fs::create_directories(golden.parent_path());
            std::string error;
            if (!testkit::WritePng(golden.string(), image, &error))
            {
                detail = error;
                return Result::Fail;
            }
            return Result::Updated;
        }
        testkit::Image want;
        std::string error;
        if (!testkit::ReadPng(golden.string(), want, &error))
        {
            detail = golden.string() + ": " + error;
            return Result::NoGolden;
        }
        testkit::Image diff;
        const testkit::CompareResult r = testkit::Compare(image, want, scene.tolerance, &diff);
        if (!r.sizeMatches)
        {
            detail = "golden is " + std::to_string(want.width) + "x" + std::to_string(want.height);
            return Result::Fail;
        }
        char buf[192];
        std::snprintf(buf, sizeof(buf), "max delta %d (allowed %d), %.3f%% pixels over %d (allowed %.2f%%), mean delta %.3f (allowed %.2f)", r.maxDelta,
                      scene.tolerance.maxDelta, r.fraction * 100.0, scene.tolerance.channel, scene.tolerance.fraction * 100.0, r.meanDelta,
                      scene.tolerance.meanDelta);
        detail = buf;
        if (!r.pass && !o.out.empty())
            testkit::WritePng((outDir / (std::string(scene.name) + ".diff.png")).string(), diff);
        return r.pass ? Result::Pass : Result::Fail;
    }

    // A partial copy must leave the rest of the destination unchanged. Distinct rows expose vertical
    // flips even when reading the copied rectangle alone would give exactly the expected pixels.
    Result CheckCopyAt(const Scene& scene, rhi::Device& dev, rhi::Texture target, const testkit::Image& image, std::string& detail, bool offset)
    {
        const rhi::IRect src{13, 19, 13 + scene.width / 2, 19 + scene.height / 2};
        const int dstX = offset ? scene.width - src.Width() - 3 : src.x0;
        const int dstY = offset ? scene.height - src.Height() - 11 : src.y0;
        rhi::TextureDesc d;
        d.width = scene.width;
        d.height = scene.height;
        d.format = rhi::RawFormat(scene.format);
        d.usage = rhi::TextureUsage_Sampled | rhi::TextureUsage_CopyDst;
        d.debugName = "copy-check";
        testkit::Image before(d.width, d.height);
        for (int y = 0; y < d.height; ++y)
            for (int x = 0; x < d.width; ++x)
            {
                auto* pixel = before.At(x, y);
                pixel[0] = (std::uint8_t)y;
                pixel[1] = (std::uint8_t)x;
                pixel[3] = 255;
            }
        const rhi::Texture copy = dev.CreateTexture(d, before.rgba.data());
        bool ok = copy && dev.BeginFrame(rhi::FrameDesc());
        if (ok)
        {
            dev.CopyTexture(copy, dstX, dstY, target, src);
            dev.EndFrame();
        }
        testkit::Image after(d.width, d.height);
        ok = ok && dev.ReadPixels(copy, {0, 0, d.width, d.height}, after.rgba) && after.rgba.size() == before.rgba.size();
        if (copy)
            dev.DestroyTexture(copy);
        if (!ok)
        {
            detail = "partial copy could not be created, recorded or read back";
            return Result::Fail;
        }
        for (int y = 0; y < d.height; ++y)
            for (int x = 0; x < d.width; ++x)
            {
                if (x >= dstX && x < dstX + src.Width() && y >= dstY && y < dstY + src.Height())
                    continue;
                if (std::memcmp(before.At(x, y), after.At(x, y), 4) != 0)
                {
                    detail = std::string(offset ? "offset" : "same-position") + " copy changed an outside pixel at " +
                             std::to_string(x) + ", " + std::to_string(y);
                    return Result::Fail;
                }
            }
        testkit::Image got(src.Width(), src.Height()), want(src.Width(), src.Height());
        for (int y = 0; y < src.Height(); ++y)
        {
            std::memcpy(got.At(0, y), after.At(dstX, dstY + y), (std::size_t)src.Width() * 4);
            std::memcpy(want.At(0, y), image.At(src.x0, src.y0 + y), (std::size_t)src.Width() * 4);
        }
        // the bits are copied; only resolves (in the copy and in ReadPixels) may round differently where a pixel's
        // samples differ
        testkit::Tolerance t;
        t.channel = t.maxDelta = scene.samples > 1 ? 2 : 0;
        t.fraction = 0.0;
        const testkit::CompareResult r = testkit::Compare(got, want, t);
        if (!r.pass)
        {
            char buf[160];
            std::snprintf(buf, sizeof(buf), "copy check: (%d, %d) %dx%d copied to (%d, %d) differs from the target: max delta %d, %d pixels", src.x0, src.y0,
                          src.Width(), src.Height(), dstX, dstY, r.maxDelta, (int)r.differing);
            detail = buf;
            return Result::Fail;
        }
        detail += offset ? ", offset copy matches" : ", same-position copy matches";
        return Result::Pass;
    }

    // The images drawn so far that a later scene is compared with (Scene::sameAs), by backend and scene
    std::map<std::string, testkit::Image>& Drawn()
    {
        static std::map<std::string, testkit::Image> drawn;
        return drawn;
    }

    bool Compared(const char* name)
    {
        for (const Scene& s : Scenes())
            if (s.sameAs && std::strcmp(s.sameAs, name) == 0)
                return true;
        return false;
    }

    // Scene::sameAs: against the other scene's image on this backend (none when --scene left it out)
    Result CheckSame(const rhi::BackendInfo& backend, const Scene& scene, const testkit::Image& image, std::string& detail)
    {
        const auto it = Drawn().find(std::string(backend.name) + "/" + scene.sameAs);
        if (it == Drawn().end())
        {
            detail += std::string("; ") + scene.sameAs + " not drawn";
            return Result::Pass;
        }
        const testkit::CompareResult r = testkit::Compare(image, it->second, scene.sameTolerance);
        char buf[160];
        std::snprintf(buf, sizeof(buf), "; against %s: max delta %d (allowed %d), %d pixel(s) over %d", scene.sameAs, r.maxDelta,
                      scene.sameTolerance.maxDelta, (int)r.differing, scene.sameTolerance.channel);
        detail += buf;
        return r.pass ? Result::Pass : Result::Fail;
    }

    // An empty frame that clears the target (the cross-frame mode's scene frame starts from what a fresh one holds).
    bool ClearTarget(rhi::Device& dev, rhi::Texture target)
    {
        if (!dev.BeginFrame(rhi::FrameDesc()))
            return false;
        rhi::PassDesc pass;
        pass.target = target;
        pass.load = rhi::LoadOp::Clear;
        pass.debugName = "clear";
        dev.BeginPass(pass);
        dev.EndPass();
        dev.EndFrame();
        return true;
    }

    // The host clears to the same color every time. Changing only an Esia image must refresh the glass over it.
    // Compare with an uncached rendering on the same device, independently of cross-backend image tolerances.
    Result CheckGlassUpdate(rhi::Device& dev, rhi::Texture target, const Scene& scene, std::string& detail)
    {
        const int x = scene.width / 2, y = scene.height / 2;
        const std::uint8_t red[] = {230, 64, 43, 255}, blue[] = {20, 91, 191, 255};
        SceneFrame frame;
        frame.data.displaySize = Vec2((float)scene.width, (float)scene.height);
        const TextureId id = frame.textures.Create({TextureFormat::RGBA8, 1, 1}, red);
        Painter p(frame.NewList());
        p.Image(id, Rect(Vec2(), frame.data.displaySize), 0);
        GlassMaterial glass;
        glass.blur = 10;
        glass.noise = 0;
        p.Rect(Rect(36, 28, (float)scene.width - 36, (float)scene.height - 28), Style().Radius(28).Glass(glass));
        render::Renderer renderer(dev);
        std::vector<std::uint8_t> center[3];
        for (int i = 0; i < 3; ++i)
        {
            render::RenderParams params;
            params.targetStatic = i < 2;
            if ((i == 1 && !frame.textures.Update(id, 0, 0, 1, 1, blue)) || !ClearTarget(dev, target) ||
                !renderer.Render(frame.data, &frame.textures, target, params) ||
                !dev.ReadPixels(target, {x, y, x + 1, y + 1}, center[i]) || center[i].size() != 4)
            {
                detail = "glass update: render or readback failed on frame " + std::to_string(i + 1);
                return Result::Fail;
            }
        }
        if (center[0][0] <= center[0][2] || center[2][2] <= center[2][0] || center[1] != center[2])
        {
            detail = "glass update: expected red, then blue matching the uncached frame";
            return Result::Fail;
        }
        detail += ", updated glass matches uncached";
        return Result::Pass;
    }

    // Reuse one renderer across equally sized targets. Only the first target can supply a full-resolution
    // copy. On the second, clear glass must use the first pyramid level even if the old copy is allocated.
    Result CheckGlassTargetSwitch(rhi::Device& dev, rhi::Texture target, const Scene& scene, std::string& detail)
    {
        rhi::TextureDesc d;
        d.width = scene.width;
        d.height = scene.height;
        d.usage = rhi::TextureUsage_RenderTarget | rhi::TextureUsage_Sampled;
        const rhi::Texture sampled = dev.CreateTexture(d);
        render::Renderer renderer(dev);
        const int x = d.width / 2, y = d.height / 2;
        auto draw = [&](rhi::Texture dst, bool red) {
            SceneFrame frame;
            frame.data.displaySize = Vec2((float)d.width, (float)d.height);
            Painter p(frame.NewList());
            p.FillRect(Rect(Vec2(), frame.data.displaySize), Color::Hex(red ? 0xe6402b : 0x145bbf));
            GlassMaterial glass;
            glass.blur = glass.noise = 0;
            p.Rect(Rect(36, 28, (float)d.width - 36, (float)d.height - 28), Style().Radius(28).Glass(glass));
            std::vector<std::uint8_t> pixel;
            return ClearTarget(dev, dst) && renderer.Render(frame.data, nullptr, dst) &&
                   dev.ReadPixels(dst, {x, y, x + 1, y + 1}, pixel) && pixel.size() == 4 &&
                   (red ? pixel[0] > pixel[2] : pixel[2] > pixel[0]);
        };
        const bool ok = sampled && draw(target, true) && draw(sampled, false) && draw(target, true);
        if (sampled)
            dev.DestroyTexture(sampled);
        if (!ok)
        {
            detail = "glass target switch: expected a red, blue, red sequence through clear glass";
            return Result::Fail;
        }
        detail += ", target switch matches";
        return Result::Pass;
    }

    // Compare the first and last texels across the 12-bit packing boundary. The normal geometry
    // and glyph scenes use subrectangles, so none of them alone catches a 4096-wide span wrapping to zero.
    Result CheckQuadUv(rhi::Device& dev, rhi::Texture target, const Scene& scene, std::string& detail)
    {
        SceneFrame f;
        f.data.displaySize = Vec2((float)scene.width, (float)scene.height);
        const std::uint8_t rgb[] = {255, 0, 0, 255, 0, 0, 255, 255, 0, 255, 0, 255, 255, 255, 0, 255};
        const std::uint8_t alpha[] = {0, 255};
        const TextureId image = f.textures.Create({TextureFormat::RGBA8, 2, 2}, rgb);
        const TextureId mask = f.textures.Create({TextureFormat::Alpha8, 2, 1}, alpha);
        DrawList& dl = f.NewList();
        dl.AddRectFilled(Rect(0, 0, 192, 128), 0xFFFFFFFFu);
        for (int row = 0; row < 2; ++row)
        {
            const float y = (float)row * 64;
            const Vec2 uv(row ? 1.0f : 4095.0f / 4096.0f, 1.0f);
            dl.AddQuad(image, Rect(0, y, 64, y + 64), {}, uv, 0xFFFFFFFFu);
            dl.AddQuad(mask, Rect(64, y, 128, y + 64), {}, uv, 0xFF000000u);
            dl.AddCoverageQuad(mask, Rect(128, y, 192, y + 64), {}, uv, 0xFF000000u);
        }
        render::Renderer renderer(dev);
        testkit::Image pixels(192, 128);
        if (!ClearTarget(dev, target) || !renderer.Render(f.data, &f.textures, target) ||
            !dev.ReadPixels(target, {0, 0, 192, 128}, pixels.rgba) || pixels.rgba.size() != 192 * 128 * 4)
        {
            detail = "quad UV check: render or readback failed";
            return Result::Fail;
        }
        for (int y : {0, 64})
        {
            for (int i = 0; i < 4; ++i)
                if (std::memcmp(pixels.At(8 + (i % 2) * 48, y + 8 + (i / 2) * 48), rgb + 4 * i, 3) != 0)
                {
                    detail = "quad UV check: image corner mismatch at row " + std::to_string(y / 64);
                    return Result::Fail;
                }
            for (int x : {64, 128})
                if (pixels.At(x + 8, y + 32)[0] < 254 || pixels.At(x + 56, y + 32)[0] > 1)
                {
                    detail = "quad UV check: incorrect coverage at column " + std::to_string(x / 64);
                    return Result::Fail;
                }
        }
        detail += ", full UV images and coverage match";
        return Result::Pass;
    }

    Result RenderAndCheck(const Options& o, const rhi::BackendInfo& backend, const Scene& scene, rhi::HeadlessDevice& h, std::string& detail)
    {
        rhi::Device& dev = *h.device;
        auto* null = dynamic_cast<rhi::NullDevice*>(&dev);
        if (!dev.GetCaps().readback && !null)
        {
            detail = "the backend has no readback (Caps::readback)";
            return Result::Fail;
        }
        render::Renderer renderer(dev);
        const render::RenderParams params = RenderParamsOf(scene);
        const int poison = null ? 0 : o.frames - 1;
        for (int i = 0; i < poison; ++i)
        {
            SceneFrame frame;
            BuildPoisonFrame(scene, frame);
            if (!renderer.Render(frame.data, nullptr, h.target, params))
            {
                detail = "Renderer::Render refused poison frame " + std::to_string(i + 1);
                return Result::Fail;
            }
        }
        if (poison > 0 && !ClearTarget(dev, h.target))
        {
            detail = "BeginFrame failed (clearing the target)";
            return Result::Fail;
        }
        SceneFrame frame;
        BuildScene(scene, frame);
        for (int r = 0; r < std::max(scene.repeat, 1); ++r)
        {
            // a repeated frame (Scene::repeat): the target as before each, the last frame's log alone
            if (r > 0 && null)
                null->ClearLog();
            else if (r > 0 && !ClearTarget(dev, h.target))
            {
                detail = "BeginFrame failed (clearing the target)";
                return Result::Fail;
            }
            frame.callbacks = 0;
            if (!renderer.Render(frame.data, &frame.textures, h.target, params))
            {
                detail = "Renderer::Render refused the frame";
                return Result::Fail;
            }
        }
        if (frame.callbacks != scene.callbacks)
        {
            detail = std::to_string(frame.callbacks) + " host callback(s) ran, " + std::to_string(scene.callbacks) + " expected";
            return Result::Fail;
        }
        if (null)
            return CheckLog(o, scene, *null, detail);
        std::vector<std::uint8_t> pixels;
        if (!dev.ReadPixels(h.target, rhi::IRect{0, 0, scene.width, scene.height}, pixels) ||
            pixels.size() != (std::size_t)scene.width * (std::size_t)scene.height * 4)
        {
            detail = "ReadPixels failed";
            return Result::Fail;
        }
        testkit::Image image(scene.width, scene.height);
        image.rgba = std::move(pixels);
        Result r = CheckImage(o, backend.name, scene, image, detail);
        if (r == Result::Pass && scene.sameAs)
            r = CheckSame(backend, scene, image, detail);
        if (Compared(scene.name))
            Drawn()[std::string(backend.name) + "/" + scene.name] = image;
        if (r == Result::Pass && scene.checkCopy)
            r = CheckCopyAt(scene, dev, h.target, image, detail, false);
        return r == Result::Pass && scene.checkCopy ? CheckCopyAt(scene, dev, h.target, image, detail, true) : r;
    }

    Result RunScene(const Options& o, const rhi::BackendInfo& backend, const Scene& scene, std::string& detail, std::string& adapter)
    {
        std::string error;
        rhi::HeadlessDevice h = backend.createHeadless(HeadlessDescOf(scene), error);
        if (!h.device || !h.target)
        {
            detail = error.empty() ? "no headless device" : error;
            return Result::Skip;
        }
        if (scene.needsDualSource && !h.device->GetCaps().dualSourceBlend)
        {
            detail = "no dual-source blending";
            return Result::Skip;
        }
        if (scene.hdr.encoding != render::HdrEncoding::None && !h.device->GetCaps().floatRenderTargets)
        {
            detail = "no float render targets (HDR output draws in one)";
            return Result::Skip;
        }
        adapter = h.adapter;
        Result r = RenderAndCheck(o, backend, scene, h, detail);
        if (r == Result::Pass && scene.checkQuadUv && h.device->GetCaps().readback)
            r = CheckQuadUv(*h.device, h.target, scene, detail);
        if (r == Result::Pass && scene.checkGlassUpdate && h.device->GetCaps().readback)
        {
            r = CheckGlassUpdate(*h.device, h.target, scene, detail);
            if (r == Result::Pass && h.device->GetCaps().sampleRenderTarget)
                r = CheckGlassTargetSwitch(*h.device, h.target, scene, detail);
        }
        // counted after the readback: reading back is checked too
        if (const std::uint32_t messages = h.device->ValidationErrors())
        {
            detail = std::to_string(messages) + " API validation message(s) (Device::ValidationErrors); " + detail;
            return Result::Fail;
        }
        return r;
    }

    bool Selected(const std::vector<std::string>& list, const char* name)
    {
        if (list.empty())
            return true;
        for (const std::string& s : list)
            if (s == name)
                return true;
        return false;
    }
}

int main(int argc, char** argv)
{
    Options o;
    o.golden = "golden";
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        auto value = [&]() -> std::string {
            if (i + 1 >= argc)
            {
                std::fprintf(stderr, "%s needs a value\n", a.c_str());
                std::exit(2);
            }
            return argv[++i];
        };
        if (a == "--backend")
            o.backends.push_back(value());
        else if (a == "--scene")
            o.scenes.push_back(value());
        else if (a == "--golden")
            o.golden = value();
        else if (a == "--out")
            o.out = value();
        else if (a == "--frames")
        {
            o.frames = std::atoi(value().c_str());
            if (o.frames < 1)
            {
                std::fprintf(stderr, "--frames needs a number >= 1\n");
                return 2;
            }
        }
        else if (a == "--update")
            o.update = true;
        else if (a == "--strict")
            o.strict = true;
        else if (a == "--list")
            o.list = true;
        else
        {
            std::fprintf(stderr, "usage: esia_conformance [--backend NAME]... [--scene NAME]... [--golden DIR] [--out DIR] [--frames N] [--update] [--strict] "
                                 "[--list]\n");
            return 2;
        }
    }

#if defined(ESIA_TEST_WARP_DLL)
    // Load the pinned WARP before DXGI creates a device, and keep it for the life of this test process.
    if (o.backends.size() == 1 && o.backends[0] == "d3d12")
    {
        if (!LoadLibraryExW(ESIA_TEST_WARP_DLL, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32))
        {
            std::fprintf(stderr, "Could not load the configured WARP (Windows error %lu)\n", GetLastError());
            return 1;
        }
        std::printf("D3D12 conformance WARP: %ls\n", ESIA_TEST_WARP_DLL);
    }
#endif
    rhi::RegisterBuiltinBackends();
    if (o.list)
    {
        std::printf("backends:");
        for (const rhi::BackendInfo& b : rhi::Backends())
            std::printf(" %s", b.name);
        std::printf("\nscenes:\n");
        for (const Scene& s : Scenes())
            std::printf("  %-16s %dx%d %s%s%s  %s\n", s.name, s.width, s.height, rhi::FormatName(s.format), s.samples > 1 ? " msaa" : "",
                        s.sampleable ? "" : " unsampled", s.covers);
        return 0;
    }
    for (const std::string& s : o.scenes)
        if (!FindScene(s.c_str()))
        {
            std::fprintf(stderr, "unknown scene '%s' (--list)\n", s.c_str());
            return 2;
        }

    int failed = 0, run = 0, skipped = 0;
    for (const rhi::BackendInfo& backend : rhi::Backends())
    {
        if (!Selected(o.backends, backend.name))
            continue;
        std::string shownAdapter;
        for (const Scene& scene : Scenes())
        {
            if (!Selected(o.scenes, scene.name))
                continue;
            std::string detail, adapter;
            const Result r = RunScene(o, backend, scene, detail, adapter);
            // which GPU the results are from: on a machine with two, the backends do not all pick the same one
            if (!adapter.empty() && adapter != shownAdapter)
            {
                std::printf("%-9s %-8s %s\n", "ADAPTER", backend.name, adapter.c_str());
                shownAdapter = adapter;
            }
            ++run;
            if (r == Result::Fail || (r == Result::NoGolden && o.strict))
                ++failed;
            if (r == Result::Skip)
                ++skipped;
            std::printf("%-9s %-8s %-16s %s\n", ResultName(r), backend.name, scene.name, detail.c_str());
        }
    }
    for (const std::string& b : o.backends)
        if (!rhi::FindBackend(b))
        {
            std::fprintf(stderr, "backend '%s' is not built into this binary (ESIA_BACKEND_<NAME>)\n", b.c_str());
            ++failed;
        }
    std::printf("%d scene run(s), %d failed, %d skipped\n", run, failed, skipped);
    if (failed > 0 || run == 0)
        return 1;
    return skipped == run ? 77 : 0;
}
