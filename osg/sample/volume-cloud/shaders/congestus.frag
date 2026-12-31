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

// Each centered RG channel contributes at most half its coefficient.
const vec2 mediumWeight = vec2(.08,.22);
const vec2 fineWeight = vec2(.06,.14);
const vec2 wispWeight = vec2(.032,.061);
const float maxDetail = dot(mediumWeight+fineWeight+wispWeight,vec2(.5));

float density(vec3 p, float footprint, bool detail) {
    float h = heightAt(p);
    if (h<=0. || h>=1.) return 0.;
    vec3 q = p - wind - vec3(.65,.18,0.)*h*h;
    vec2 region = field(vec3(q.xy/41.,.38),0.);
    float cover = (coverage-.5)*.93 + .61*(region.r-.5);
    float lod = log2(float(textureSize(volume,0).x)*footprint);
    // Share the low frequency core across altitude, retain 3D lobes in the detail.
    vec3 shapePos = vec3(q.xy*.8,h*1.35);
    // Break up horizontal sections without separating the vertical core.
    q = mat3(.80,-.48,.36, .60,.64,-.48, 0.,.60,.80)*q;
    vec2 shape = field(shapePos/14. + vec3(.23,.62,.17),max(0.,lod-log2(14.)));
    float d = dot(shape,vec2(.36,.64)) + cover - .46 - .34*smoothstep(.42,.98,h);
    // Secondary turrets broaden into lobes near their individual tops.
    vec2 turret = field(vec3(shapePos.xy/6.,.4),max(0.,lod-log2(6.)));
    float summit = .56+.42*turret.r;
    float cap = smoothstep(.32,summit,h)*(1.-smoothstep(summit,1.,h));
    d += .22*cap*(turret.g-.32);
    // Turbulent mist spreads sideways near the base. Keep the upper
    // turrets sharply defined where the buoyant core rises out of it.
    float edge = mix(.055,.012,smoothstep(.08,.42,h));
    if (d<=-edge-maxDetail) return 0.;
    if (detail) {
        vec2 medium = field(q.yzx/5.6,max(0.,lod-log2(5.6)));
        vec2 fine = field(q.zxy/1.65 + wind*.06,max(.25,lod-log2(1.65)));
        vec2 wisps = field(q.xyz/.55 - wind*.13,max(.8,lod-log2(.55)));
        d += (dot(wisps-.5,wispWeight) + dot(medium-.5,mediumWeight) + dot(fine-.5,fineWeight));
    }
    return smoothstep(-edge,.23,d)*smoothstep(0.,.10,h)*(1.-smoothstep(.8,1.,h));
}

float shadow(vec3 p) {
    float reach = min(maxDistance,max(0.,(layer.x+layer.y-p.z)/sun.z));
    float tau = 0., start = 0.;
    for (int j=1;j<=8;++j) {
        float u = float(j)/8.;
        float endT = reach*u*u*u;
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

// Keep the noise bandwidth fixed when refining quadrature within a shell.
const int filterCells = 3;
const int samplesPerCell = 2;

struct Segment {
    float opacity;
    vec2 moments;
    float meanDistance;
    float response;
};

Segment integrateSegment(vec3 ray, float t, float ds, float footprint) {
    const int samples = filterCells*samplesPerCell;
    // Local offsets keep the centroid stable even for thin distant segments.
    float spacing = ds/float(samples);
    float alpha = 0.;
    float firstMoment = 0., secondMoment = 0., response = 0.;
    for (int j=0; j<samples; ++j) {
        float offset = (float(j)+.5)*spacing-.5*ds;
        float rho = density(eye+ray*(t+offset),footprint,true);
        float absorb = 1.-exp(-layer.z*spacing*rho);
        float weight = (1.-alpha)*absorb;
        firstMoment += weight*offset;
        secondMoment += weight*offset*offset;
        response += weight*(1.-.69*exp(-rho*6.));
        alpha += weight;
    }
    if (alpha<=0.) return Segment(0.,vec2(0.),t,0.);
    vec2 raw = vec2(alpha*t+firstMoment,alpha*t*t+2.*t*firstMoment+secondMoment);
    return Segment(alpha,raw,t+firstMoment/alpha,response/alpha);
}

vec3 lighting(vec3 ray, float t, float forward, float response) {
    vec3 p = eye + ray*t;
    float tau = shadow(p);
    // Higher orders travel further and lose directionality.
    float scatter = forward*exp(-tau) + .38*exp(-.25*tau) + .16*exp(-.0625*tau);
    vec3 ambient = mix(vec3(.045,.069,.134),vec3(.26,.42,.72),heightAt(p));
    vec3 source = ambient + light*scatter*response;
    return mix(haze,source,exp(-.0013*t*t));
}

vec4 clouds(vec3 ray, float pixelAngle, float mu) {
    float nearT, farT;
    if (coverage<=0. || !intersectLayer(ray,nearT,farT)) return vec4(0.);
    float forward = .42*phase(mu,.64)+.58*phase(mu,-.24);
    float scale = log(1.+maxDistance/3.)/float(primarySteps);
    float first = floor(log(1.+nearT/3.)/scale);
    float ratio = exp(scale);
    float edge = 3.*exp(first*scale);
    float start = nearT;
    float trans = 1.;
    vec3 sum = vec3(0.);
    for (int i=0; i<primarySteps && start<farT && trans>=.001; ++i) {
        float cellWidth = edge*(ratio-1.);
        edge *= ratio;
        float endT = min(farT,edge-3.);
        float ds = endT-start;
        if (ds<=0.) continue;
        // Composite midpoint rule: adjacent nodes remain evenly spaced across
        // each interval. Evaluate lighting once at the visible centroid.
        float t = start + .5*ds;
        start = endT;
        float footprint = max(t*pixelAngle,cellWidth/float(filterCells));
        Segment segment = integrateSegment(ray,t,ds,footprint);
        if (segment.opacity<=0.) continue;
        moments += trans*segment.moments;
        vec3 source = lighting(ray,segment.meanDistance,forward,segment.response);
        sum += trans*segment.opacity*source;
        trans *= 1.-segment.opacity;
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
