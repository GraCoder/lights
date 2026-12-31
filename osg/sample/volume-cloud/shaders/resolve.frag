#version 330 compatibility
in vec3 direction;
flat in vec3 eye;
in vec2 uv;
layout(location=0) out vec4 color;
layout(location=1) out vec2 depthStats; // mean and standard deviation (km)
uniform sampler2D currentCloud, currentMoments, pastCloud, pastDepth;
uniform mat4 previousVP;
uniform vec3 previousEye, windDelta;
uniform bool validHistory;

void main() {
    // Fixed sample lattice. Reconstruct the current frame with a bounded
    // Catmull-Rom filter, including pixels where history is invalid.
    vec2 texel = 1./vec2(textureSize(currentCloud,0));
    vec2 grid = uv/texel-.5;
    vec2 f = fract(grid);
    vec2 corner = (floor(grid)+.5)*texel;
    vec2 w0 = -.5*f*(1.-f)*(1.-f);
    vec2 w3 = -.5*f*f*(1.-f);
    vec2 w12 = 1.-w0-w3;
    vec2 w2 = f*(.5+f*(2.-1.5*f));
    vec2 center = corner+texel*w2/w12;
    vec2 lo = corner-texel, hi = corner+2.*texel;
    vec4 fresh = texture(currentCloud,center)*w12.x*w12.y
        + texture(currentCloud,vec2(lo.x,center.y))*w0.x*w12.y
        + texture(currentCloud,vec2(hi.x,center.y))*w3.x*w12.y
        + texture(currentCloud,vec2(center.x,lo.y))*w12.x*w0.y
        + texture(currentCloud,vec2(center.x,hi.y))*w12.x*w3.y;
    fresh /= 1.-(w0.x+w3.x)*(w0.y+w3.y);
    vec4 a = texture(currentCloud,corner);
    vec4 b = texture(currentCloud,corner+vec2(texel.x,0.));
    vec4 c = texture(currentCloud,corner+vec2(0.,texel.y));
    vec4 d = texture(currentCloud,corner+texel);
    vec4 low = min(min(a,b),min(c,d)), high = max(max(a,b),max(c,d));
    fresh = clamp(fresh,low,high);
    color = fresh;
    float opacity = texture(currentCloud,uv).a;
    vec2 moments = texture(currentMoments,uv).rg/max(opacity,1e-5);
    float depth = moments.x;
    float sigma = sqrt(max(0.,moments.y-depth*depth));
    depthStats = vec2(depth,sigma);
    if (!validHistory || fresh.a<.002 || depth<=0.) return;

    vec3 ray = normalize(direction);
    vec3 oldPoint = eye + ray*depth - windDelta;
    vec4 clip = previousVP*vec4(oldPoint,1.);
    if (clip.w<=0.) return;
    vec2 oldUV = .5+.5*clip.xy/clip.w;
    if (any(lessThan(oldUV,vec2(0.))) || any(greaterThan(oldUV,vec2(1.)))) return;

    // Differentiate the perspective divide along the ray. Pure rotation
    // leaves all depths coincident, translation separates them in pixels.
    vec4 slope = previousVP*vec4(ray,0.);
    vec2 pixels = vec2(textureSize(pastCloud,0));
    vec2 derivative = .5*pixels*(slope.xy-clip.xy/clip.w*slope.w)/clip.w;
    float spread = length(derivative)*sigma;
    vec2 pastStats = texture(pastDepth,oldUV).rg;
    float residual = abs(pastStats.x-length(oldPoint-previousEye));
    float tolerance = max(.03*depth,min(sigma,pastStats.y));
    vec4 past = texture(pastCloud,oldUV);
    float error = residual/tolerance;
    float trust = 1./(1.+spread*spread+error*error);
    past = clamp(past,low,high);
    color = mix(fresh,past,.62*trust);
}
