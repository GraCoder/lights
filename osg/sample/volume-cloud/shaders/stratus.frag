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

// Periods are in km. Project the footprint onto the band axes.
float band(vec2 xy, vec2 period, float slice, vec3 width, float shear, float h) {
    vec3 texels = vec3(width.xy/period,width.z*shear)*vec3(textureSize(volume,0));
    return textureLod(volume,vec3(xy/period,slice+shear*h),log2(max(max(texels.x,texels.y),texels.z))).r-.5;
}

const mat2 flow = mat2(.965,-.263,.263,.965);
float density(vec3 p, vec3 width, bool detail) {
    float h = heightAt(p);
    if (h<=0. || h>=1.) return 0.;
    vec2 q = flow*(p.xy-wind.xy);
    float front = band(q,vec2(41.,29.),.38,width,0.,h);
    float lift = band(q+vec2(4.,9.),vec2(17.,11.),.19,width,0.,h);
    q.y += 1.25*lift+.68*front;
    q.x -= .38*h;
    width.x += .38*width.z;
    float roll = band(q,vec2(7.,3.2),.27,width,0.,h);

    // Resolve the largest turbulent folds on both view and light rays.
    float fold = band(q,vec2(2.6,1.25),.17,width,.22,h);
    // The same moisture surplus sets optical density and vertical extent.
    float center = .46+.14*lift+.13*roll+.12*fold;
    float z = (h-center)/(h<center ? .34 : .42);
    float surplus = coverage-.5 + .56*front + .40*lift + .27*roll + .18*fold - .48*z*z;
    const vec2 detailWeight = vec2(.12,.07);
    const float onset = -.14;
    if (surplus<=onset-dot(detailWeight,vec2(.5))) return 0.;
    if (detail) {
        surplus += detailWeight.x*band(q,vec2(1.1,.60),.65,width,.34,h)
                 + detailWeight.y*band(q,vec2(.48,.26),.32,width,.50,h);
    }
    float cloud = smoothstep(onset,.30,surplus);
    return cloud*smoothstep(0.,.08,min(h,1.-h));
}

float shadow(vec3 p) {
    float reach = min(maxDistance,(layer.x+layer.y-p.z)/sun.z);
    vec3 projected = vec3(abs(flow*sun.xy),sun.z/layer.y);
    float tau = 0., start = 0.;
    // Resolve nearby folds first, then integrate the broader canopy.
    for (int j=1;j<=5;++j) {
        float u = float(j)/5.;
        float endT = reach*u*u;
        float ds = endT-start;
        tau += density(p+sun*(start+.5*ds),ds*projected,false)*ds;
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

vec4 clouds(vec3 ray, float pixelAngle, float mu) {
    float nearT, farT;
    if (coverage<=0. || !intersectLayer(ray,nearT,farT)) return vec4(0.);
    float span = farT-nearT;
    float forward = phase(mu,.45);
    vec3 projected = vec3(abs(flow*ray.xy),abs(ray.z)/layer.y);
    float count = float(primarySteps);
    const int samples = 3;
    const vec3 nodes = vec3(-1./3.,0.,1./3.);
    float start = nearT;
    float trans = 1.;
    vec3 sum = vec3(0.);
    for (int i=0; i<primarySteps && start<farT && trans>=.001; ++i) {
        // Sample the same normalized heights on neighbouring rays.
        float u = float(i+1)/count;
        float endT = nearT + span*mix(u,u*u,.9*smoothstep(3.,24.,span));
        float ds = endT-start;
        if (ds<=0.) continue;
        // Composite midpoint rule: adjacent nodes remain evenly spaced across
        // each interval. Evaluate lighting once at the visible centroid.
        float t = start + .5*ds;
        start = endT;
        vec3 pixel = t*pixelAngle*vec3(1.,1.,1./layer.y);
        vec3 footprint = max(pixel,projected*(ds/float(samples)));
        vec3 rho = vec3(0.);
        for (int j=0; j<samples; ++j)
            rho[j] = density(eye+ray*(t+ds*nodes[j]),footprint,true);
        if (dot(rho,vec3(1.))<=.0003) continue;
        // Integrate opacity at each node, then light the visible centroid.
        vec3 attenuation = exp(-layer.z*(ds/float(samples))*rho);
        vec3 weights = vec3(1.,attenuation.x,attenuation.x*attenuation.y)*(1.-attenuation);
        float alpha = dot(weights,vec3(1.));
        if (alpha<1e-6) continue;
        weights /= alpha;
        // Accumulate at the actual density nodes, before centroid lighting.
        vec3 distances = t + ds*nodes;
        t = dot(distances,weights);
        moments += trans*alpha*vec2(t,dot(distances*distances,weights));
        vec3 p = eye + ray*t;
        float tau = shadow(p);
        // Direct light and diffuse fill follow the same optical thickness.
        vec3 diffuse = haze*mix(.13,.48,heightAt(p));
        vec3 source = diffuse + light*(.42*forward*exp(-tau)+.34*exp(-.35*tau));
        source = mix(haze,source,exp(-.0013*t*t));
        sum += trans*alpha*source;
        trans *= 1.-alpha;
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
