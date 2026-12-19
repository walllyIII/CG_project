// The four CC0 sets are decoded once. Two texture arrays keep the surface
// pass within the 16 sampler minimum. Alpha is linear even in an sRGB texture.
#include "scene/materials.hpp"
#include "scene/startup.hpp"
#include "engine/log.hpp"
#include "engine/paths.hpp"
#include "engine/texture.hpp"
#include <algorithm>
#include <cstdlib>
#include <memory>
#include <string>
#define STBI_WINDOWS_UTF8
#define STBI_ONLY_JPEG
#define STBI_MAX_DIMENSIONS 4096
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

namespace {
constexpr int kSize = 2048;
constexpr int kDepth = 4;
const char* const kSet[kDepth] = {"rust_coarse_01", "metal_plate_02", "gravelly_sand", "rusty_metal_sheet"};
using Pixels = std::unique_ptr<stbi_uc, decltype(&stbi_image_free)>;
Pixels readMap(const std::string& path) {
    int width=0,height=0,channels=0;
    Pixels data(stbi_load(path.c_str(), &width, &height, &channels, 3), stbi_image_free);
    if (!data || width!=kSize || height!=kSize) {
        logger::warn("survey: missing or invalid 2K image: %s",path.c_str());
        data.reset();
    }
    return data;
}
GLuint makeLayers(GLenum format) {
    GLuint t=0;
    glCreateTextures(GL_TEXTURE_2D_ARRAY,1,&t);
    glTextureStorage3D(t,12,format,kSize,kSize,kDepth);
    glTextureParameteri(t,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTextureParameteri(t,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTextureParameteri(t,GL_TEXTURE_WRAP_S,GL_REPEAT);
    glTextureParameteri(t,GL_TEXTURE_WRAP_T,GL_REPEAT);
    float limit=1;
    glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY,&limit);
    glTextureParameterf(t,GL_TEXTURE_MAX_ANISOTROPY,std::min(4.0f,limit));
    return t;
}
}

void MaterialLibrary::loadSurveyMaps() {
    const char* flag = std::getenv("TITANIC_MAPS");
    if (flag && std::string(flag)=="0") return;
    const auto custom=paths::fromEnv(L"TITANIC_ASSETS");
    const auto root=custom.empty() ? paths::join(paths::exeDir(),"assets\\salvage") : custom;
    m_surface = makeLayers(GL_SRGB8_ALPHA8);
    m_relief = makeLayers(GL_RGBA8);
    std::vector<unsigned char> color(kSize*kSize*4), detail(kSize*kSize*4);
    for (int i=0;i<kDepth;++i) {
        const std::string base=paths::join(root,kSet[i]);
        // Keep a single set resident on the CPU at a time. stb_image in
        // this translation unit provides per-thread JPEG failure state.
        auto diffuseJob=startup::prepare(4,[base]{return readMap(base+"_Diffuse.jpg");});
        auto normalJob=startup::prepare(5,[base]{return readMap(base+"_nor_gl.jpg");});
        auto arm=readMap(base+"_arm.jpg");
        auto diffuse=diffuseJob.get();
        auto normal=normalJob.get();
        if (!diffuse || !normal || !arm) {
            tex::destroy(m_surface); tex::destroy(m_relief);
            logger::warn("survey: using the procedural fallback");
            return;
        }
        // File origin top left -> GL UVs bottom left. Keep the GL normal Y positive.
        for (int y=0;y<kSize;++y) for(int x=0;x<kSize;++x) {
            int src=((kSize-1-y)*kSize+x)*3, dst=(y*kSize+x)*4;
            auto* a=arm.get()+src;
            std::copy_n(diffuse.get()+src,3,color.data()+dst);
            color[dst+3]=a[1];
            detail[dst]=normal.get()[src];
            detail[dst+1]=normal.get()[src+1];
            detail[dst+2]=a[0];
            detail[dst+3]=a[2];
        }
        glTextureSubImage3D(m_surface,0,0,0,i,kSize,kSize,1,GL_RGBA,GL_UNSIGNED_BYTE,color.data());
        glTextureSubImage3D(m_relief,0,0,0,i,kSize,kSize,1,GL_RGBA,GL_UNSIGNED_BYTE,detail.data());
    }
    glGenerateTextureMipmap(m_surface);
    glGenerateTextureMipmap(m_relief);
    logger::info("survey: 4 CC0 materials, 12 maps at 2048x2048, sRGB albedo and linear N/ARM");
}
