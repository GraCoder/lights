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
uniform vec3 sun, haze, light;
uniform vec3 wind;

const float maxDistance = 65.; // km

float heightAt(vec3 p) { return (p.z-layer.x)/layer.y; }
vec2 field(vec3 p, float lod) { return textureLod(volume,p,lod).rg; }

// Correlated lower and upper surfaces define one continuous blanket.
float density(vec3 p, float footprint, bool detail) {
    vec2 xy = p.xy-wind.xy;
    float h = heightAt(p);
    float texels = float(textureSize(volume,0).x)*footprint;
    vec2 bank = field(vec3(xy/41.,.38),0.);
    vec2 roll = field(vec3(xy/22.+vec2(.23,.62),.19),log2(texels/22.));
    float cover = coverage-.5 + .52*(bank.r-.5) + .62*(roll.r-.5);
    vec2 folds = field(vec3(xy/4.,.27),log2(texels/4.));
    cover += .22*(folds.r-.5)+.18*(folds.g-.35);
    float bottom = .15+.12*(bank.g-.5)+.06*(roll.g-.5)+.11*(folds.r-.5);
    float top = min(.98,bottom+.74*smoothstep(-.20,.32,cover));
    if (h<=bottom || h>=top) return 0.;
    float envelope = smoothstep(0.,.11,h-bottom)*smoothstep(0.,.18,top-h);
    float mass = smoothstep(-.12,.35,cover);
    if (detail) {
        vec2 ripples = field(vec3(xy/1.2,h*.35),log2(texels/1.2));
        mass *= .45+.8*folds.g+.45*ripples.r;
    }
    return mass*envelope;
}

float shadow(vec3 p) {
    float reach = min(maxDistance,max(0.,(layer.x+layer.y-p.z)/sun.z));
    float tau = 0., start = 0.;
    for (int j=1;j<=4;++j) {
        float u = float(j)/4.;
        float endT = reach*u;
        float ds = endT-start;
        tau += density(p+sun*(start+.5*ds),ds,false)*ds;
        start = endT;
    }
    return tau*layer.z;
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

vec3 lighting(vec3 ray, float t, float forward) {
    vec3 p = eye + ray*t;
    float tau = shadow(p);
    // Diffuse skylight transmitted through a sheet of droplets.
    float diffuse = mix(.16,.57,heightAt(p));
    vec3 source = haze*diffuse + light*(.48*forward*exp(-tau)+.32*exp(-.4*tau));
    return mix(haze,source,exp(-.0013*t*t));
}

// Composite one interval at its visible centroid, keeping both distance
// moments at the actual density nodes for temporal reconstruction.
void integrateSegment(vec3 ray, float t, float ds, float pixelAngle,
                      float forward, inout vec3 sum, inout float trans) {
    const int samples = 3;
    const vec3 nodes = vec3(-1./3.,0.,1./3.);
    float footprint = max(t*pixelAngle,ds/float(samples));
    vec3 rho = vec3(0.);
    for (int j=0; j<samples; ++j)
        rho[j] = density(eye+ray*(t+ds*nodes[j]),footprint,true);
    if (dot(rho,vec3(1.))<=.0003) return;
    vec3 attenuation = exp(-layer.z*(ds/float(samples))*rho);
    vec3 weights = vec3(1.,attenuation.x,attenuation.x*attenuation.y)*(1.-attenuation);
    float alpha = dot(weights,vec3(1.));
    if (alpha<1e-6) return;
    weights /= alpha;
    // Accumulate at the actual density nodes, before centroid lighting.
    vec3 distances = t + ds*nodes;
    t = dot(distances,weights);
    moments += trans*alpha*vec2(t,dot(distances*distances,weights));
    vec3 source = lighting(ray,t,forward);
    sum += trans*alpha*source;
    trans *= 1.-alpha;
}

vec4 clouds(vec3 ray, float pixelAngle, float mu) {
    float nearT, farT;
    if (coverage<=0. || !intersectLayer(ray,nearT,farT)) return vec4(0.);
    float span = farT-nearT;
    float forward = phase(mu,.45);
    float count = float(primarySteps);
    float nearBias = .9*smoothstep(3.,24.,span);
    float start = nearT;
    float trans = 1.;
    vec3 sum = vec3(0.);
    for (int i=0; i<primarySteps && start<farT && trans>=.001; ++i) {
        // Sample the same normalized heights on neighbouring rays.
        float u = float(i+1)/count;
        float endT = nearT + span*mix(u,u*u,nearBias);
        float ds = endT-start;
        if (ds<=0.) continue;
        float t = start + .5*ds;
        start = endT;
        integrateSegment(ray,t,ds,pixelAngle,forward,sum,trans);
    }
    return vec4(sum,1.-trans);
}

void main() {
    moments = vec2(0.);
    vec3 ray = normalize(direction);
    float mu = clamp(dot(sun,ray),-1.,1.);
    float pixelAngle = max(length(dFdx(ray)),length(dFdy(ray)));
    color = clouds(ray,pixelAngle,mu);
}
