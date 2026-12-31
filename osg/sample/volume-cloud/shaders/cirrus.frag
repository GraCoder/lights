#version 330 compatibility
in vec3 direction;
flat in vec3 eye;
layout(location=0) out vec4 color;
layout(location=1) out vec2 moments; // opacity-weighted distance and squared distance
uniform sampler3D volume;
uniform float coverage;
uniform int primarySteps;
uniform vec3 layer;      // base altitude (km), thickness (km), extinction (1/km)

// World space in km, Z up. Intersect the local horizontal cloud layer.
uniform vec3 sun, light;
uniform vec3 wind;

const float maxDistance = 65.; // km

float heightAt(vec3 p) { return (p.z-layer.x)/layer.y; }
vec2 field(vec3 p, float lod) { return textureLod(volume,p,lod).rg; }

const mat2 strandBasis = mat2(.96,-.28,.28,.96);

// Thin ice clouds. Warp the horizontal field at two scales, then shear
// finer strands with height. Keep the vertical envelope for fly-through.
vec2 cirrusUV(vec2 xy, float h, out vec2 bank, out vec2 curl) {
    vec2 q = strandBasis*(xy-wind.xy);
    bank = field(vec3(q/48.,.63),0.);
    curl = field(vec3(q/vec2(32.,15.),.23),0.);
    q.y += 1.82*(bank.r-.5) + .47*(curl.r-.5) + .05*h
         + .14*(field(vec3(q/vec2(13.,6.),.29),0.).r-.5);
    return q;
}

float cirrusDensity(vec3 p, float width) {
    float h = heightAt(p);
    vec2 bank, curl;
    vec2 q = cirrusUV(p.xy,h,bank,curl);
    float z = h-.5-.22*(curl.r-.5);
    float envelope = exp(-96.*z*z)*smoothstep(0.,.12,min(h,1.-h));
    float mask = smoothstep(.42,.77,bank.r*.60 + curl.g*.40 + coverage-.5);
    if (mask*envelope<1e-5) return 0.;
    float texels = float(textureSize(volume,0).x)*width;
    float sheet = field(vec3(q/vec2(47.,8.5),.64),max(0.,log2(texels/8.5))).r;
    float fibre = field(vec3(q/vec2(24.,1.25),.44),max(0.,log2(texels/1.25))).r;
    float filament = field(vec3(q/vec2(8.5,.52),.43),log2(texels/.52)).r;
    float wisp = field(vec3(q/vec2(18.,1.22),.31),log2(texels/1.22)).r;
    float strand = smoothstep(.23,.84,.72*sheet+.28*fibre);
    // Thin filaments occupy narrow bands of the advected field.
    float ice = .22 + .90*smoothstep(.32,.68,wisp) + .66*smoothstep(.33,.67,filament);
    return ice*mask*strand*strand*envelope;
}

float phase(float mu,float g) {
    return (1.-g*g)/pow(1.+g*g-2.*g*mu,1.5);
}

bool intersectLayer(vec3 ray, out float nearT, out float farT) {
    nearT = 0.;
    farT = maxDistance;
    float base = layer.x, thickness = layer.y;
    if (abs(ray.z) < 1e-6) {
        if (eye.z <= base || eye.z >= base+thickness) return false;
    } else {
        vec2 hits = (vec2(base,base+thickness)-eye.z)/ray.z;
        nearT = max(0.,min(hits.x,hits.y));
        farT = min(farT,max(hits.x,hits.y));
    }
    return nearT<farT;
}

vec4 clouds(vec3 ray, float pixelAngle, float mu) {
    float nearT, farT;
    if (coverage<=0. || !intersectLayer(ray,nearT,farT)) return vec4(0.);
    float span = farT-nearT;
    float ds = span/float(primarySteps);
    vec2 projected = abs(strandBasis*ray.xy);
    float crossWidth = ds*max(projected.y,projected.x*.06);
    float trans = 1.;
    for (int i=0; i<primarySteps; ++i) {
        float t = nearT + (float(i)+.5)*ds;
        float rho = cirrusDensity(eye+ray*t,max(crossWidth,t*pixelAngle));
        float alpha = 1.-exp(-rho*ds*layer.z);
        moments += trans*alpha*vec2(t,t*t);
        trans *= 1.-alpha;
    }
    // Single scattering in optically thin ice, with forward diffraction.
    vec3 source = vec3(.31,.41,.56) + light*(.53+.24*phase(mu,.68));
    float visibility = exp(-.00072*nearT*nearT);
    moments *= visibility;
    return vec4(source,1.)*((1.-trans)*visibility);
}

void main() {
    moments = vec2(0.);
    vec3 ray = normalize(direction);
    float mu = clamp(dot(sun,ray),-1.,1.);
    float pixelAngle = max(length(dFdx(ray)),length(dFdy(ray)));
    color = clouds(ray,pixelAngle,mu);
}
