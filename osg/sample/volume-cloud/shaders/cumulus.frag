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

float density(vec3 p, float footprint, bool detail) {
    float h = heightAt(p);
    if (h<=0. || h>=1.) return 0.;
    vec3 q = p - wind - vec3(.65,.18,0.)*h*h;
    vec2 region = field(vec3(q.xy/41.,.38),0.);
    float cover = (coverage-.5)*.93 + .61*(region.r-.5);
    float lod = log2(float(textureSize(volume,0).x)*footprint);
    vec2 shape = field(q/14. + vec3(.23,.62,.17),max(0.,lod-log2(14.)));
    float tower = smoothstep(.22,.85,region.r*.6+shape.r*.4);
    float profile = .25*(1.-smoothstep(0.,.12,h)) + .55*smoothstep(.16,.52+.48*tower,h);
    float d = dot(shape,vec2(.54,.46)) + cover - .33 - profile;
    if (d<=0.) return 0.;
    // The coarse light ray uses the mean of the same erosion spectrum.
    const vec2 mediumWeight = vec2(.05,.13);
    const vec2 fineWeight = vec2(.04,.08);
    const vec2 wispWeight = vec2(.02,.04);
    const float core = .58;
    if (d<core) {
        float erosion = dot(mediumWeight+fineWeight+wispWeight,vec2(.5));
        if (detail) {
            vec2 medium = field(q.yzx/5.6,max(0.,lod-log2(5.6)));
            vec2 fine = field(q.zxy/1.65 + wind*.06,max(.25,lod-log2(1.65)));
            vec2 wisps = field(q.xyz/.55 - wind*.13,max(.8,lod-log2(.55)));
            erosion = dot(1.-medium,mediumWeight) + dot(1.-fine,fineWeight)
                    + dot(1.-wisps,wispWeight);
        }
        d -= erosion*(1.-smoothstep(0.,core,d));
    }
    return smoothstep(0.,.31,d)*smoothstep(0.,.06,h)*(1.-smoothstep(.8,1.,h));
}

float shadow(vec3 p) {
    float reach = min(layer.y,max(0.,(layer.x+layer.y-p.z)/sun.z));
    float tau = 0., start = 0.;
    for (int j=1;j<=5;++j) {
        float u = float(j)*.2;
        float endT = reach*u*u;
        float ds = endT-start;
        tau += density(p+sun*(start+.5*ds),max(.16,ds*.45),false)*ds;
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

vec3 lighting(vec3 ray, float t, float forward, float response, float mu) {
    vec3 p = eye + ray*t;
    float tau = shadow(p);
    float rim = phase(mu,.80)*exp(-tau)*.08;
    float scatter = rim + forward*exp(-tau) + .29*exp(-.32*tau) + .095*exp(-.09*tau);
    vec3 ambient = mix(vec3(.045,.069,.134),vec3(.26,.42,.72),heightAt(p));
    vec3 source = ambient + light*scatter*response;
    return mix(haze,source,exp(-.0013*t*t));
}

// Composite one interval at its visible centroid, keeping both distance
// moments at the actual density nodes for temporal reconstruction.
void integrateSegment(vec3 ray, float t, float ds, float cellWidth, float pixelAngle,
                      float forward, float mu, inout vec3 sum, inout float trans) {
    const int samples = 2;
    const vec2 nodes = vec2(-.25,.25);
    float footprint = max(t*pixelAngle,cellWidth/float(samples));
    vec2 rho = vec2(0.);
    for (int j=0; j<samples; ++j)
        rho[j] = density(eye+ray*(t+ds*nodes[j]),footprint,true);
    if (dot(rho,vec2(1.))<=.0003) return;
    // Integrate opacity at each node, then light the visible centroid.
    vec2 attenuation = exp(-layer.z*(ds/float(samples))*rho);
    vec2 weights = vec2(1.,attenuation.x)*(1.-attenuation);
    float alpha = dot(weights,vec2(1.));
    if (alpha<1e-6) return;
    weights /= alpha;
    // Accumulate at the actual density nodes, before centroid lighting.
    vec2 distances = t + ds*nodes;
    t = dot(distances,weights);
    moments += trans*alpha*vec2(t,dot(distances*distances,weights));
    float response = 1.-.69*dot(weights,exp(-rho*6.));
    vec3 source = lighting(ray,t,forward,response,mu);
    sum += trans*alpha*source;
    trans *= 1.-alpha;
}

vec4 clouds(vec3 ray, float pixelAngle, float mu) {
    float nearT, farT;
    if (coverage<=0. || !intersectLayer(ray,nearT,farT)) return vec4(0.);
    float forward = .42*phase(mu,.64)+.58*phase(mu,-.24);
    const float shellOrigin = 3.;
    float scale = log(1.+maxDistance/shellOrigin)/float(primarySteps);
    float first = floor(log(1.+nearT/shellOrigin)/scale);
    float ratio = exp(scale);
    float edge = shellOrigin*exp(first*scale);
    float start = nearT;
    float trans = 1.;
    vec3 sum = vec3(0.);
    for (int i=0; i<primarySteps && start<farT && trans>=.001; ++i) {
        float cellWidth = edge*(ratio-1.);
        edge *= ratio;
        float endT = min(farT,edge-shellOrigin);
        float ds = endT-start;
        if (ds<=0.) continue;
        float t = start + .5*ds;
        start = endT;
        integrateSegment(ray,t,ds,cellWidth,pixelAngle,forward,mu,sum,trans);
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
