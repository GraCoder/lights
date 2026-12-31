#pragma once
#include <osg/Texture2D>
#include <osg/StateSet>
#include <algorithm>
#include <array>
#include <complex>
#include <limits>
#include <numbers>
#include <random>
#include <vector>

// Artistic controls. Wind is a percentage, independent of river current.
struct WaveControls {
    float amplitude;
    float wind = 35.f;
    float windFactor() const { return std::clamp(wind / 100.f, 0.f, 1.f); }
    float ripple(float reference) const {
        float a = amplitude / reference;
        return (1.5f*a / (.5f+a)) * (.3f + 2.f*windFactor());
    }
    float foam(float reference) const {
        float a = amplitude / reference;
        return std::clamp(.15f + .25f*a + .7f*windFactor(), 0.f, 1.f);
    }
};

// RGB stores height and slope. Alpha marks high, convex wave crests.
class FftWaves {
    using Complex = std::complex<float>;
    static constexpr int N = 128;
    static constexpr float tau = 2 * std::numbers::pi_v<float>;
    struct Mode { Complex initial; float omega, shortWave; };
    std::vector<Mode> modes;
    std::vector<Complex> field;
    std::array<Complex,N/2> roots;
    osg::ref_ptr<osg::Image> image = new osg::Image;
    float spacing;
    double previous = std::numeric_limits<double>::quiet_NaN();
    float previousWind = -1.f;

    // Unscaled radix-2 inverse transform. Spectrum energy is normalized once below.
    void inverse(Complex* p, int stride) const {
        for (int i=1, j=0; i<N; ++i) {
            int bit = N/2;
            while (j & bit) { j ^= bit; bit >>= 1; }
            j ^= bit;
            if (i<j) std::swap(p[i*stride],p[j*stride]);
        }
        for (int size=2; size<=N; size*=2)
            for (int i=0; i<N; i+=size)
                for (int j=0; j<size/2; ++j) {
                    auto& a = p[(i+j)*stride];
                    auto& b = p[(i+j+size/2)*stride];
                    Complex t = b * roots[j*(N/size)];
                    b = a-t;
                    a += t;
                }
    }
public:
    FftWaves(osg::StateSet& state, float length, float windSpeed)
        : modes(N*N), field(N*N), spacing(length/N) {
        for (int i=0; i<N/2; ++i) roots[i] = std::polar(1.f,tau*i/N);
        std::mt19937 rng(42);
        std::normal_distribution<float> gaussian;
        float energy = 0;
        float L = windSpeed*windSpeed/9.81f;
        for (int y=0; y<N; ++y) for (int x=0; x<N; ++x) {
            if ((!x && !y) || x==N/2 || y==N/2) continue;
            float kx = tau*(x<N/2 ? x : x-N)/length;
            float ky = tau*(y<N/2 ? y : y-N)/length;
            float k2 = kx*kx + ky*ky;
            float along = .28f*kx + .96f*ky;
            // Directional Phillips spectrum, with reduced upwind energy.
            float power = std::exp(-1/(k2*L*L)-k2*spacing*spacing*.35f)
                        * (.08f+.92f*along*along/k2) / (k2*k2);
            if (along<0) power *= .09f;
            auto& mode = modes[y*N+x];
            mode.initial = Complex{gaussian(rng),gaussian(rng)} * std::sqrt(power);
            mode.omega = std::sqrt(9.81f*std::sqrt(k2));
            mode.shortWave = k2*spacing*spacing / (.5f + k2*spacing*spacing);
            energy += std::norm(mode.initial);
        }
        for (auto& mode : modes) mode.initial *= .4f*std::sqrt(2.f/energy);
        image->allocateImage(N,N,1,GL_RGBA,GL_FLOAT);
        image->setInternalTextureFormat(GL_RGBA32F_ARB);
        auto texture = new osg::Texture2D(image.get());
        texture->setFilter(osg::Texture::MIN_FILTER,osg::Texture::LINEAR_MIPMAP_LINEAR);
        texture->setFilter(osg::Texture::MAG_FILTER,osg::Texture::LINEAR);
        texture->setWrap(osg::Texture::WRAP_S,osg::Texture::REPEAT);
        texture->setWrap(osg::Texture::WRAP_T,osg::Texture::REPEAT);
        state.setTextureAttribute(0,texture);
        state.addUniform(new osg::Uniform("spectrum",0));
        state.addUniform(new osg::Uniform("tileLength",length));
    }

    void update(double seconds, float wind) {
        if (seconds==previous && wind==previousWind) return;
        previous = seconds;
        previousWind = wind;
        // Change short-wave energy without resetting the phase of any mode.
        for (int i=0; i<N*N; ++i) {
            const auto& mode = modes[i];
            float gain = 1.f + 1.6f*(wind-.35f)*mode.shortWave;
            field[i] = mode.initial * std::polar(gain,float(-seconds*mode.omega));
        }
        for (int i=0; i<N; ++i) inverse(field.data()+i*N,1);
        for (int i=0; i<N; ++i) inverse(field.data()+i,N);
        // Taking the real part pairs each travelling mode with its conjugate.
        auto h = [this](int x,int y) { return field[((y+N)%N)*N+(x+N)%N].real(); };
        auto dst = reinterpret_cast<float*>(image->data());
        for (int y=0; y<N; ++y) for (int x=0; x<N; ++x) {
            float center = h(x,y), left = h(x-1,y), right = h(x+1,y);
            float down = h(x,y-1), up = h(x,y+1);
            *dst++ = center;
            *dst++ = (right-left)/(2*spacing);
            *dst++ = (up-down)/(2*spacing);
            // Negative discrete Laplacian in grid units keeps the two tile scales comparable.
            float convexity = 4*center-left-right-down-up;
            *dst++ = std::clamp((center-.28f)*2.5f,0.f,1.f)
                   * std::clamp((convexity-.015f)*9.f,0.f,1.f);
        }
        image->dirty();
    }
};
