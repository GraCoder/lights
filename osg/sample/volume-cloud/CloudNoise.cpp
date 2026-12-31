#include <osg/Texture3D>
#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

// Bake periodic value noise and inverted cellular distance once.
osg::ref_ptr<osg::Texture3D> makeNoise() {
    constexpr int size = 128, cells = 8, side = size / cells;
    static_assert((cells & (cells-1)) == 0 && size % cells == 0);
    constexpr int mask = cells-1;
    std::mt19937 rng(927);
    auto random = [&]() { return float(rng() >> 8) / 16777216.f; };
    std::vector<osg::Vec4> grid(cells*cells*cells);
    for (auto& v : grid) v.set(random(), random(), random(), random());
    auto cell = [&](int x, int y, int z) -> const osg::Vec4& {
        return grid[(x&mask) + cells*((y&mask) + cells*(z&mask))];
    };
    auto fade = [](float t) { return t*t*(3-2*t); };
    auto mix = [](float a, float b, float t) { return a + (b-a)*t; };
    osg::ref_ptr<osg::Image> image = new osg::Image;
    image->allocateImage(size,size,size,GL_RGBA,GL_UNSIGNED_BYTE);
    for (int z=0; z<size; ++z) for (int y=0; y<size; ++y) for (int x=0; x<size; ++x) {
        int i=x/side, j=y/side, k=z/side;
        float u=(x%side+.5f)/side, v=(y%side+.5f)/side, w=(z%side+.5f)/side;
        auto row = [&](int b, int c) {
            return mix(cell(i,b,c).w(), cell(i+1,b,c).w(), fade(u));
        };
        float value = mix(mix(row(j,k),row(j+1,k),fade(v)),
                          mix(row(j,k+1),row(j+1,k+1),fade(v)),fade(w));
        float d = 1;
        for (int c=-1; c<=1; ++c) for (int b=-1; b<=1; ++b) for (int a=-1; a<=1; ++a) {
            const auto& p = cell(i+a,j+b,k+c);
            float dx=a+p.x()-u, dy=b+p.y()-v, dz=c+p.z()-w;
            d = std::min(d, dx*dx+dy*dy+dz*dz);
        }
        auto pixel = image->data(x,y,z);
        pixel[0] = static_cast<unsigned char>(255*value);
        pixel[1] = static_cast<unsigned char>(255*(1-std::sqrt(d)));
        pixel[2] = pixel[3] = 255;
    }
    osg::ref_ptr<osg::Texture3D> tex = new osg::Texture3D(image);
    for (auto axis : {osg::Texture::WRAP_S, osg::Texture::WRAP_T, osg::Texture::WRAP_R})
        tex->setWrap(axis, osg::Texture::REPEAT);
    tex->setFilter(osg::Texture::MIN_FILTER, osg::Texture::LINEAR_MIPMAP_LINEAR);
    tex->setFilter(osg::Texture::MAG_FILTER, osg::Texture::LINEAR);
    return tex;
}
