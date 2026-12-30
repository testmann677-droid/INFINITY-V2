#pragma once
#include <d3d11.h>
#include <string>

namespace render {

struct Frame {
  ID3D11Device* device = nullptr;
  ID3D11DeviceContext* ctx = nullptr;
  IDXGISwapChain1* swap = nullptr;
};

} // namespace render
