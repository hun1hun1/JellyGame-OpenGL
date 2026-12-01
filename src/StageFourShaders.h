#pragma once

namespace StageFour {
inline constexpr auto screenVertex = R"(#version 330 core
out vec2 uv;
void main()
{
    vec2 triangle = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    uv = triangle;
    gl_Position = vec4(triangle * 2.0 - 1.0, 0.0, 1.0);
})";

inline constexpr auto noiseGlsl = R"(
vec2 noiseDirection(vec2 p)
{
    vec2 q = mod(p, 289.0);
    float x = mod((34.0 * q.x + 1.0) * q.x, 289.0) + q.y;
    x = mod((34.0 * x + 1.0) * x, 289.0);
    x = fract(x / 41.0) * 2.0 - 1.0;
    return normalize(vec2(x - floor(x + 0.5), abs(x) - 0.5));
}
float gradientNoise(vec2 value)
{
    vec2 cell = floor(value), remainder = fract(value);
    vec2 t = remainder * remainder * remainder * (remainder * (remainder * 6.0 - 15.0) + 10.0);
    float bottom = mix(dot(noiseDirection(cell), remainder),
        dot(noiseDirection(cell + vec2(1, 0)), remainder - vec2(1, 0)), t.x);
    float top = mix(dot(noiseDirection(cell + vec2(0, 1)), remainder - vec2(0, 1)),
        dot(noiseDirection(cell + vec2(1)), remainder - vec2(1)), t.x);
    return mix(bottom, top, t.y) + 0.5;
}
)";

inline constexpr auto worldVertex = R"(
layout(location=0) in vec3 position;
layout(location=1) in vec2 texcoord;
layout(location=2) in vec3 normal;
layout(location=3) in vec4 tangent;
uniform mat4 model, cameraView, viewProjection, lightViewProjection;
uniform mat3 normalMatrix;
uniform float handedness, sceneTime, displacement, swellSpeed;
uniform int surfaceKind;
out vec3 worldPosition, worldNormal;
out vec4 worldTangent, shadowPosition;
out vec2 meshUv;
out float eyeDistance;
void main()
{
    vec3 local = position;
    if (surfaceKind == 4) {
        local.y = displacement * gradientNoise((texcoord + vec2(sceneTime * swellSpeed / 100.0)) * 10.0);
    }
    vec4 world = model * vec4(local, 1.0);
    meshUv = texcoord;
    worldPosition = world.xyz;
    worldNormal = normalize(normalMatrix * normal);
    worldTangent = vec4(normalize(mat3(model) * tangent.xyz), tangent.w * handedness);
    shadowPosition = lightViewProjection * world;
    eyeDistance = -(cameraView * world).z;
    gl_Position = viewProjection * world;
})";

inline constexpr auto worldFragment = R"(
in vec3 worldPosition, worldNormal;
in vec4 worldTangent, shadowPosition;
in vec2 meshUv;
in float eyeDistance;
out vec4 color;

uniform sampler2D albedoMap, normalMap, metalMap, emissionMap, shadowMap, cameraDepth;
uniform samplerCube skyMap;
uniform mat4 invProjection;
uniform int surfaceKind;
uniform bool shadowPass, receiveShadows, softShadows, transparentSurface;
uniform bool hasAlbedo, hasNormal, hasMetal, hasEmission, hasSky, alphaClip;
uniform vec2 uvScale, uvOffset, renderSize, waterScale;
uniform vec4 baseColor, secondColor, fresnelColor, reflectColor, emissionColor;
uniform vec4 shallowColor, deepColor;
uniform float cutoff, normalStrength, metallic, smoothness, sceneTime, specSmoothnessFromAlpha;
uniform float fresnelPower, reflectIntensity, reflectionSmoothness, reflectionScale, textureBrightness, colorBrightness;
uniform float waveSpeed, swellSpeed, liquidDepth, edgeDistortion, noiseScale, liquidTiling, liquidSpeed;
uniform float shadowStrength, shadowDistance, shadowBias;
uniform vec3 cameraPosition, cameraForward, lightDirection, lightColor, ambientSky, ambientGround, skyMultiplier;
uniform bool orthographicCamera;
uniform mat3 skyRotation;

vec3 environment(vec3 ray)
{
    vec3 answer = mix(ambientGround, ambientSky, clamp(ray.y * 0.5 + 0.5, 0.0, 1.0));
    return hasSky ? texture(skyMap, skyRotation * vec3(ray.x, ray.y, -ray.z)).rgb * skyMultiplier : answer;
}

float shadow(vec3 n)
{
    if (!receiveShadows || eyeDistance > shadowDistance) return 1.0;
    vec3 uvz = shadowPosition.xyz / shadowPosition.w * 0.5 + 0.5;
    if (any(lessThan(uvz, vec3(0))) || any(greaterThan(uvz, vec3(1)))) return 1.0;
    float bias = shadowBias * (1.1 - clamp(dot(n, lightDirection), 0.0, 1.0));
    float shade = 0.0;
    if (softShadows) {
        vec2 stepSize = 1.0 / vec2(textureSize(shadowMap, 0));
        for (int x = -1; x <= 1; ++x) for (int y = -1; y <= 1; ++y) {
            shade += step(uvz.z - bias, texture(shadowMap, uvz.xy + vec2(x,y) * stepSize).r);
        }
        shade /= 9.0;
    } else {
        shade = step(uvz.z - bias, texture(shadowMap, uvz.xy).r);
    }
    return mix(1.0, shade, shadowStrength * (1.0 - smoothstep(shadowDistance * 0.9, shadowDistance, eyeDistance)));
}

vec3 tangentToWorld(vec3 value, vec3 n)
{
    vec3 tangent = worldTangent.xyz - n * dot(n, worldTangent.xyz);
    if (dot(tangent, tangent) < 1e-6) tangent = cross(n, abs(n.y) > 0.9 ? vec3(1,0,0) : vec3(0,1,0));
    tangent = normalize(tangent);
    return normalize(mat3(tangent, cross(n, tangent) * worldTangent.w, n) * value);
}

vec3 unpackNormal(vec3 sampleColor, float strength)
{
    vec2 xy = (sampleColor.xy * 2.0 - 1.0) * strength;
    return normalize(vec3(xy, sqrt(max(1.0 - dot(xy,xy), 0.02))));
}

void main()
{
    vec2 uv = meshUv * uvScale + uvOffset;
    vec4 texel = hasAlbedo ? texture(albedoMap, uv) : vec4(1.0);
    vec4 surface = texel * baseColor;
    if (alphaClip && surface.a < cutoff) discard;
    if (shadowPass) return;
    vec3 n = normalize(worldNormal);
    if (!gl_FrontFacing) n = -n;
    vec3 viewDirection = orthographicCamera ? -cameraForward : normalize(cameraPosition - worldPosition);
    if (surfaceKind == 5) {
        color = vec4(surface.rgb, transparentSurface ? surface.a : 1.0);
        return;
    }
    if (surfaceKind == 1 || surfaceKind == 2) {
        // Shader Graph blends the two base channels before its Fresnel and main-light reflection.
        vec3 inverseTexture = 1.0 - texel.rgb;
        vec3 main = surfaceKind == 1 ? mix(baseColor.rgb, secondColor.rgb * inverseTexture,
            inverseTexture - colorBrightness) : texel.rgb * baseColor.rgb;
        float rim = pow(1.0 - clamp(dot(n, viewDirection), 0.0, 1.0), max(0.001, fresnelPower));
        float highlight = clamp((dot(reflect(-viewDirection, n), lightDirection) - reflectionScale + reflectionSmoothness)
            * reflectIntensity, 0.0, 1.0);
        vec3 jelly = mix(mix(main, fresnelColor.rgb, rim), reflectColor.rgb * highlight, highlight);
        color = vec4(surfaceKind == 2 ? jelly * (1.0 + textureBrightness) : jelly, 1.0);
        return;
    }

    if (surfaceKind == 3) {
        vec2 coords = (meshUv * liquidTiling + vec2(sceneTime * liquidSpeed)) * noiseScale;
        float height = gradientNoise(coords);
        float dx = (gradientNoise(coords + vec2(0.015, 0.0)) - height) / 0.015;
        float dy = (gradientNoise(coords + vec2(0.0, 0.015)) - height) / 0.015;
        n = tangentToWorld(normalize(vec3(-dx * normalStrength, -dy * normalStrength, 1.0)), n);
    } else if (surfaceKind == 4) {
        vec2 screen = gl_FragCoord.xy / renderSize;
        float depth = texture(cameraDepth, screen).r;
        vec4 original = invProjection * vec4(screen * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
        float thickness = max(0.0, -original.z / original.w - eyeDistance);
        surface = mix(shallowColor, deepColor, clamp(thickness / max(liquidDepth, 1e-4), 0.0, 1.0));
        vec2 directions = vec2(sceneTime * waveSpeed / 100.0, -sceneTime * waveSpeed / 100.0);
        vec2 ripples = meshUv * max(waterScale, vec2(0.01));
        vec2 wave = vec2(gradientNoise((ripples + directions) * 13.0),
                         gradientNoise((ripples + directions.yx) * 17.0)) * 2.0 - 1.0;
        if (hasNormal) {
            wave = texture(normalMap, ripples + directions).xy + texture(normalMap, ripples + directions.yx).xy - 1.0;
        }
        float fade = edgeDistortion > 0.0 ? clamp(thickness / edgeDistortion, 0.0, 1.0) : 1.0;
        n = tangentToWorld(normalize(vec3(wave * normalStrength * fade, 1.0)), n);
    } else if (hasNormal) {
        n = tangentToWorld(unpackNormal(texture(normalMap, uv).rgb, normalStrength), n);
    }

    float nl = max(dot(n, lightDirection), 0.0);
    vec3 halfVector = normalize(viewDirection + lightDirection);
    float nh = max(dot(n, halfVector), 0.0);
    float vh = max(dot(viewDirection, halfVector), 0.0);
    vec4 metalTexel = hasMetal ? texture(metalMap, uv) : vec4(metallic, 1, 1, 1);
    float metal = clamp(metalTexel.r, 0.0, 1.0);
    float gloss = clamp(smoothness * (specSmoothnessFromAlpha > 0.5 ? texel.a : metalTexel.a), 0.0, 1.0);
    float roughness = max(0.055, (1.0 - gloss) * (1.0 - gloss));
    float rough2 = roughness * roughness;
    float denominator = nh * nh * (rough2 - 1.0) + 1.0;
    float specular = min(2.0, rough2 / max(0.001, denominator * denominator * max(0.15, 4.0 * vh * vh)));
    vec3 specColor = mix(vec3(0.04), surface.rgb, metal);
    vec3 diffuse = surface.rgb * (1.0 - metal) * 0.96;
    vec3 hemisphere = mix(ambientGround, ambientSky, n.y * 0.5 + 0.5);
    vec3 indirect = diffuse * (hemisphere + environment(n) * 0.32);
    indirect += environment(reflect(-viewDirection, n)) * specColor * gloss * 0.22;
    vec3 lit = (diffuse + specColor * specular) * lightColor * nl * shadow(n) + indirect;
    lit += emissionColor.rgb * (hasEmission ? texture(emissionMap, uv).rgb : vec3(1.0));
    color = vec4(lit, transparentSurface ? surface.a : 1.0);
})";

inline constexpr auto skyFragment = R"(#version 330 core
in vec2 uv;
out vec4 color;
uniform samplerCube skyMap;
uniform mat4 invViewProjection;
uniform vec3 multiplier, eye;
uniform mat3 skyRotation;
uniform bool orthographicCamera;
uniform vec3 forward;
void main()
{
    vec4 point = invViewProjection * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
    vec3 ray = orthographicCamera ? normalize(forward + (point.xyz / point.w - eye - forward * dot(point.xyz / point.w - eye, forward)) * 0.025)
        : normalize(point.xyz / point.w - eye);
    color = vec4(texture(skyMap, skyRotation * vec3(ray.x, ray.y, -ray.z)).rgb * multiplier, 1.0);
})";

inline constexpr auto composeFragment = R"(#version 330 core
in vec2 uv;
out vec4 color;
uniform sampler2D mainPass, minimap;
uniform vec2 screenSize;
uniform vec4 mapPixels, mapUv, lensOne, lensTwo;
uniform bool lensEnabled, showMap, useMask;
vec2 distortion(vec2 sampleUv)
{
    if (!lensEnabled) return sampleUv;
    sampleUv = (sampleUv - 0.5) * lensTwo.z + 0.5;
    vec2 ray = lensOne.zw * (sampleUv - 0.5 - lensOne.xy);
    float radius = length(ray);
    if (radius < 1e-6) return sampleUv;
    float factor = lensTwo.w > 0.0 ? tan(radius * lensTwo.x) / (radius * lensTwo.y + 0.000061)
        : lensTwo.x * atan(radius * lensTwo.y) / radius;
    return sampleUv + ray * (factor - 1.0);
}
void main()
{
    vec3 scene = texture(mainPass, distortion(uv)).rgb;
    if (showMap) {
        vec2 local = (uv * screenSize - mapPixels.xy) / mapPixels.zw;
        if (all(greaterThanEqual(local, vec2(0))) && all(lessThanEqual(local, vec2(1)))) {
            float mask = useMask ? 1.0 - smoothstep(0.491, 0.5, length(local - 0.5)) : 1.0;
            scene = mix(scene, texture(minimap, mapUv.xy + local * mapUv.zw).rgb, mask);
        }
    }
    color = vec4(max(scene, vec3(0)), 1.0);
})";
}
