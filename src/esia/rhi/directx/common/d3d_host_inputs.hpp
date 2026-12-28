// Render-target binding implicitly unbinds aliases from every shader stage, including the
// slots Esia never sets. Save just those aliases, outside the ordinary VS/PS state snapshot.
#pragma once
#include "d3d_util.hpp"

namespace esia::rhi::d3d
{
    template <class Context, class Resource, class View, UINT Slots>
    class HostInputs
    {
        using Get = decltype(&Context::PSGetShaderResources);
        using Set = decltype(&Context::PSSetShaderResources);

        struct Binding
        {
            Set set;
            UINT slot;
            ComPtr<View> view;
        };
        std::vector<Binding> saved_;

        void UnbindStage(Context* context, Resource* target, Get get, Set set, UINT first = 0)
        {
            View* views[Slots];
            (context->*get)(first, Slots - first, views);
            for (UINT i = 0; i < Slots - first; ++i)
            {
                View* view = views[i];
                if (!view)
                    continue;
                ComPtr<Resource> source;
                view->GetResource(&source);
                if (source.Get() != target)
                {
                    view->Release();
                    continue;
                }
                // Keep the reference from GetShaderResources through the frame. Clear the alias
                // explicitly so OMSetRenderTargets never has to resolve a read/write conflict.
                saved_.push_back({set, first + i, {}});
                saved_.back().view.Attach(view);
                View* none = nullptr;
                (context->*set)(first + i, 1, &none);
            }
        }

    public:
        void Unbind(Context* context, Resource* target)
        {
            UnbindStage(context, target, &Context::PSGetShaderResources, &Context::PSSetShaderResources, kTextureSlots);
            UnbindStage(context, target, &Context::VSGetShaderResources, &Context::VSSetShaderResources, kTextureSlots);
            UnbindStage(context, target, &Context::GSGetShaderResources, &Context::GSSetShaderResources);
            if constexpr (requires { &Context::CSGetShaderResources; })   // D3D11
            {
                UnbindStage(context, target, &Context::HSGetShaderResources, &Context::HSSetShaderResources);
                UnbindStage(context, target, &Context::DSGetShaderResources, &Context::DSSetShaderResources);
                UnbindStage(context, target, &Context::CSGetShaderResources, &Context::CSSetShaderResources);
            }
        }

        void Restore(Context* context)
        {
            for (auto i = saved_.rbegin(); i != saved_.rend(); ++i)
                (context->*i->set)(i->slot, 1, i->view.GetAddressOf());
            saved_.clear();
        }
    };
}
