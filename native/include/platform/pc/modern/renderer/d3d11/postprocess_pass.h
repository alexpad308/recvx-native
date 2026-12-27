#ifndef RECVX_POSTPROCESS_PASS_H
#define RECVX_POSTPROCESS_PASS_H
#include "platform/pc/modern/renderer/postprocess.h"
#include <memory>
struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11ShaderResourceView;
struct ID3D11RenderTargetView;
namespace recvx {
class PostProcessPass {
public:
    PostProcessPass();
    ~PostProcessPass();
    bool initialize(ID3D11Device *device, const PostProcessOptions &options,
                    unsigned width, unsigned height, std::string &error);
    bool update(const PostProcessOptions &options, std::string &error);
    // The source texture contains only the film. Coordinates are pixel edges
    // on the current UI target, including the display-aspect fit.
    struct MovieViewport {float left,top,width,height;};
    bool draw(ID3D11DeviceContext *context, ID3D11ShaderResourceView *source,
              ID3D11RenderTargetView *destination, const MovieViewport *movie, bool reconstructed,
              std::string &error);
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
#endif
