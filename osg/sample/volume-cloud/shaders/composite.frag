#version 330 compatibility
in vec3 direction;
flat in vec3 eye;
in vec2 uv;
out vec4 color;
uniform sampler2D resolved;
uniform sampler3D volume;
uniform vec3 sun, haze, light;
vec2 field(vec3 p, float lod) { return textureLod(volume,p,lod).rg; }
void main() {
    vec3 ray = normalize(direction);
    float mu = clamp(dot(sun,ray),-1.,1.);
    float day = smoothstep(.0,.42,sun.z);
    vec3 sky = mix(vec3(.018,.105,.32)*(.58+.42*day),haze,exp(-max(ray.z,0.)*5.));
    sky += light*(.055*pow(max(mu,0.),8.)+.46*pow(max(mu,0.),180.)+14.*smoothstep(.99994,.99998,mu));
    // The ground is behind the cloud layer when looking down from above.
    if (ray.z < 0.) {
        float t = min(100.,eye.z/(-ray.z));
        vec2 xy = eye.xy + ray.xy*t;
        float f = field(vec3(xy/32.,.17),0.).r + .35*field(vec3(xy/6.,.47),0.).r;
        vec3 ground = mix(vec3(.018,.05,.048),vec3(.125,.145,.063),smoothstep(.33,1.,f));
        sky = mix(haze,ground,exp(-.058*t));
    }
    vec4 cloud = texture(resolved,uv);
    vec3 rgb = cloud.rgb + sky*(1.-cloud.a);
    rgb *= .81;
    rgb = rgb*(2.51*rgb+.03)/(rgb*(2.43*rgb+.59)+.14);
    color = vec4(pow(clamp(rgb,0.,1.),vec3(1./2.2)),1.);
}
