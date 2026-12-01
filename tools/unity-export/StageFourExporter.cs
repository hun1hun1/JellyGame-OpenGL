using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEngine;
using UnityEngine.Rendering;
using UnityEngine.Rendering.Universal;
using UnityEngine.UI;
using Object = UnityEngine.Object;

public sealed partial class StageOneExporter
{
    public static void ExportVisualBatch()
    {
        string[] args = Environment.GetCommandLineArgs();
        int index = Array.IndexOf(args, "-jelly-stage4-root");
        if (index < 0 || index + 1 == args.Length)
        {
            throw new ArgumentException("Specify -jelly-stage4-root followed by the output directory.");
        }
        bool references = args.Contains("-jelly-stage4-reference");
        new StageOneExporter(args[index + 1]).ExportPlay(true, true, references);
    }

    private VisualRecord CaptureVisuals(GameObject[] roots, Camera camera, MainCamera_Action follow,
        PlayerController logic, SkinnedMeshRenderer renderer, DataManager data, bool renderReferences)
    {
        var sun = RenderSettings.sun ?? FindPlayComponents<Light>(roots).Single(light => light.type == LightType.Directional);
        var pipeline = GraphicsSettings.currentRenderPipeline as UniversalRenderPipelineAsset;
        var overview = FindPlayComponents<TopDownCameraFollow>(roots).Single();
        var minimapCamera = overview.GetComponent<Camera>();
        var minimapImage = FindPlayComponents<RawImage>(roots).Single(item => item.texture == minimapCamera.targetTexture);
        var arrow = FindPlayComponents<MinimapArrow>(roots).Single();
        var volumes = roots.SelectMany(root => root.GetComponentsInChildren<Volume>(true)).ToArray();
        var lensVolume = volumes.FirstOrDefault(item =>
            item.sharedProfile != null && item.sharedProfile.TryGet<LensDistortion>(out _));
        var lens = new LensRecord();
        if (lensVolume != null && lensVolume.sharedProfile.TryGet(out LensDistortion distortion))
        {
            lens = new LensRecord
            {
                enabled = lensVolume.isActiveAndEnabled && distortion.active && distortion.intensity.overrideState &&
                    camera.GetUniversalAdditionalCameraData().renderPostProcessing,
                intensity = distortion.intensity.value,
                axis = new Vector2(distortion.xMultiplier.value, distortion.yMultiplier.value),
                center = distortion.center.value,
                scale = distortion.scale.value,
            };
        }
        Animator animator = logic.jellyAnimator;
        var animation = animator.runtimeAnimatorController.animationClips.Distinct().ToDictionary(clip => clip.name);
        var idle = animation["HeartBear_Idle"];
        var walk = animation["HeartBearJelly_Walking"];
        var jump = animation["HeartBear_JumpingFixed"];
        var output = new VisualRecord
        {
            unityVersion = Application.unityVersion,
            cameraMask = camera.cullingMask,
            perspectiveFov = camera.fieldOfView,
            clearFlags = (int)camera.clearFlags,
            clearColor = camera.backgroundColor,
            lightDirection = -sun.transform.forward, lightColor = sun.color.linear,
            lightIntensity = sun.intensity, shadowStrength = sun.shadowStrength,
            shadowBias = sun.shadowBias, shadowNormalBias = sun.shadowNormalBias,
            shadowResolution = pipeline != null ? pipeline.mainLightShadowmapResolution : 2048,
            shadowDistance = pipeline != null ? pipeline.shadowDistance : 50,
            softShadows = sun.shadows == LightShadows.Soft,
            ambientSky = RenderSettings.ambientSkyColor.linear * RenderSettings.ambientIntensity,
            ambientGround = RenderSettings.ambientGroundColor.linear * RenderSettings.ambientIntensity,
            sky = CaptureSky(RenderSettings.skybox),
            lens = lens,
            minimap = CaptureMinimap(roots, minimapCamera, overview, minimapImage, arrow),
            idle = CaptureMotion(animator, renderer, idle, 30),
            walk = CaptureMotion(animator, renderer, walk, 30),
            jump = CaptureMotion(animator, renderer, jump, 30),
            cloth = CaptureCloth(renderer),
        };
        output.cases = MakeComparisonCases(roots, follow, data, idle, jump);
        var water = GameObject.CreatePrimitive(PrimitiveType.Plane);
        try
        {
            water.transform.position = output.cases[0].position + new Vector3(4, -0.45f, 0);
            water.transform.localScale = new Vector3(0.75f, 1, 0.6f);
            var mesh = water.GetComponent<MeshFilter>().sharedMesh;
            var surface = water.GetComponent<MeshRenderer>();
            surface.sharedMaterial = AssetDatabase.LoadAssetAtPath<Material>("Assets/Shaders/WaterShaderGraph.mat");
            output.waterProbe = CaptureDraw(surface, mesh, PlayMeshFile(mesh, "visual-water"), "water fixture");
            water.SetActive(false);
            if (renderReferences)
            {
                WriteUnityReferences(camera, minimapCamera, overview, arrow, animator, follow, output.cases, idle, jump, water);
            }
        }
        finally
        {
            Object.DestroyImmediate(water);
        }
        Debug.Log($"Stage 4 visuals: minimap {output.minimap.width}x{output.minimap.height}, camera masks " +
            $"{output.cameraMask}/{output.minimap.mask}, {output.cloth.distances.Length} cloth render vertices, " +
            $"{output.cloth.sourceCount} cloth coefficients.");
        return output;
    }

    private SkyRecord CaptureSky(Material material)
    {
        if (material == null || !(material.GetTexture("_Tex") is Cubemap source))
        {
            return null;
        }
        string path = AssetDatabase.GetAssetPath(source);
        var importer = (TextureImporter)AssetImporter.GetAtPath(path);
        bool restore = !importer.isReadable;
        try
        {
            if (restore)
            {
                importer.isReadable = true;
                importer.SaveAndReimport();
                source = AssetDatabase.LoadAssetAtPath<Cubemap>(path);
            }
            int mip = 0;
            while ((source.width >> mip) > 256 && mip + 1 < source.mipmapCount)
            {
                ++mip;
            }
            int inputSize = source.width >> mip;
            int outputSize = Mathf.Min(inputSize, 256);
            int step = inputSize / outputSize;
            const string file = "visual/cubemap.rgba32f";
            using (var writer = new BinaryWriter(File.Create(Destination(file))))
            {
                for (int face = 0; face < 6; ++face)
                {
                    var pixels = source.GetPixels((CubemapFace)face, mip);
                    for (int y = 0; y < outputSize; ++y)
                    {
                        for (int x = 0; x < outputSize; ++x)
                        {
                            Color average = Color.clear;
                            for (int row = 0; row < step; ++row)
                                for (int column = 0; column < step; ++column)
                                    average += pixels[(y * step + row) * inputSize + x * step + column];
                            WriteVector(writer, (Vector4)(average / (step * step)));
                        }
                    }
                }
            }
            return new SkyRecord
            {
                id = Reference(source), file = file, size = outputSize,
                tint = material.GetColor("_Tint"), exposure = material.GetFloat("_Exposure"), rotation = material.GetFloat("_Rotation"),
            };
        }
        finally
        {
            if (restore)
            {
                importer.isReadable = false;
                importer.SaveAndReimport();
            }
        }
    }

    private MinimapRecord CaptureMinimap(GameObject[] roots, Camera camera, TopDownCameraFollow follow,
        RawImage image, MinimapArrow arrow)
    {
        Canvas canvas = image.canvas.rootCanvas;
        var scaler = canvas.GetComponent<CanvasScaler>();
        var mask = image.GetComponentInParent<Mask>();
        var rect = mask != null ? (RectTransform)mask.transform : image.rectTransform;
        var icons = FindPlayComponents<SpriteRenderer>(roots).Where(item => item.enabled && item.sprite != null &&
            (camera.cullingMask & (1 << item.gameObject.layer)) != 0).Select(item =>
        {
            Sprite sprite = item.sprite;
            string id = Reference(sprite.texture);
            var descriptor = (AssetImporter.GetAtPath(assets[id].path) as TextureImporter);
            return new IconRecord
            {
                id = SceneId(item), layer = item.gameObject.layer, texture = assets[id].originalFile,
                srgb = descriptor == null || descriptor.sRGBTexture, color = item.color,
                vertices = sprite.vertices, uv = sprite.uv, triangles = sprite.triangles.Select(i => (int)i).ToArray(),
                localToWorld = Columns(item.localToWorldMatrix),
            };
        }).ToArray();
        return new MinimapRecord
        {
            rotation = camera.transform.rotation, offset = follow.offset, smooth = follow.smoothSpeed,
            fov = camera.fieldOfView, orthographic = camera.orthographic, size = camera.orthographicSize,
            near = camera.nearClipPlane, far = camera.farClipPlane, mask = camera.cullingMask,
            clear = camera.backgroundColor, clearFlags = (int)camera.clearFlags,
            width = camera.targetTexture.width, height = camera.targetTexture.height,
            canvasSize = scaler.referenceResolution, match = scaler.matchWidthOrHeight,
            anchor = (rect.anchorMin + rect.anchorMax) * 0.5f, position = rect.anchoredPosition,
            dimensions = rect.sizeDelta, pivot = rect.pivot, capturedRect = rect.rect.size,
            uvRect = image.uvRect, useMask = mask != null,
            arrowOffset = arrow.offset, arrowOrigin = arrow.transform.position, arrowRotation = arrow.transform.rotation,
            arrowOnlyYaw = arrow.syncOnlyYRotation,
            arrowIds = arrow.GetComponentsInChildren<Renderer>().Select(SceneId).ToArray(),
            icons = icons,
        };
    }

    private static ClothRecord CaptureCloth(SkinnedMeshRenderer renderer)
    {
        var cloth = renderer.GetComponent<Cloth>();
        var settings = renderer.GetComponent<SoftBody3D>();
        var simulation = cloth.vertices;
        var coefficients = cloth.coefficients;
        var sampled = new Mesh();
        var distances = new float[renderer.sharedMesh.vertexCount];
        float maxSeam = 0;
        try
        {
            if (simulation.Length != coefficients.Length || simulation.Length == 0)
            {
                throw new InvalidOperationException($"Cloth coefficient mapping unavailable: {simulation.Length}/{coefficients.Length}.");
            }
            renderer.BakeMesh(sampled, false);
            var unscaledPose = sampled.vertices;
            renderer.BakeMesh(sampled, true);
            float bestFit = float.PositiveInfinity;
            foreach (var vertices in new[] { renderer.sharedMesh.vertices, unscaledPose, sampled.vertices })
            {
                float summedError = 0, maxError = 0;
                var mapping = new int[vertices.Length];
                for (int index = 0; index < vertices.Length; ++index)
                {
                    int nearest = 0;
                    float error = float.PositiveInfinity;
                    for (int candidate = 0; candidate < simulation.Length; ++candidate)
                    {
                        float cost = (simulation[candidate] - vertices[index]).sqrMagnitude;
                        if (cost < error)
                        {
                            nearest = candidate;
                            error = cost;
                        }
                    }
                    summedError += error;
                    maxError = Mathf.Max(maxError, error);
                    mapping[index] = nearest;
                }
                if (summedError < bestFit)
                {
                    bestFit = summedError;
                    maxSeam = Mathf.Sqrt(maxError);
                    for (int index = 0; index < mapping.Length; ++index)
                    {
                        distances[index] = settings.useHybridSoftness
                            ? Mathf.Min(settings.softness, coefficients[mapping[index]].maxDistance) : settings.softness;
                    }
                }
            }
        }
        finally
        {
            Object.DestroyImmediate(sampled);
        }
        return new ClothRecord
        {
            distances = distances, sourceCount = coefficients.Length, maximumVertexDifference = maxSeam,
            damping = settings.damping, stretching = settings.stretchingStiffness, bending = settings.bendingStiffness,
            velocityScale = settings.worldVelocityScale, accelerationScale = settings.worldAccelerationScale,
            rebuildFrames = 2,
        };
    }

    private static ComparisonRecord[] MakeComparisonCases(GameObject[] roots, MainCamera_Action follow,
        DataManager data, AnimationClip idle, AnimationClip jump)
    {
        var transform = follow.target;
        var floor = GameSampleExporter.FindFloor(roots, transform.position);
        var ray = new Ray(transform.position, Vector3.down);
        Collider collider = floor.GetComponents<Collider>().First(item => item.enabled && !item.isTrigger);
        if (!collider.Raycast(ray, out RaycastHit hit, 100))
        {
            throw new InvalidOperationException("Cannot locate the start floor for visual comparisons.");
        }
        CharacterController player = transform.GetComponent<CharacterController>();
        Vector3 idlePosition = hit.point + Vector3.up * (player.bounds.extents.y + player.skinWidth * transform.lossyScale.y);
        float startScale = transform.localScale.x, size = follow.GetComponent<Camera>().orthographicSize;
        return new[]
        {
            new ComparisonRecord { name = "idle", position = idlePosition, meshScale = startScale, size = size, clip = idle.name },
            new ComparisonRecord { name = "jump", position = idlePosition + Vector3.up * 1.6f,
                meshScale = startScale, size = size, clip = jump.name, time = 0.25f },
            new ComparisonRecord { name = "growth", position = idlePosition + Vector3.up * 3.0f,
                meshScale = data.scalePerLevel[1], size = size + data.scaleChangedPlusSize, clip = idle.name },
            new ComparisonRecord { name = "chocolate", position = new Vector3(22, -8, -49),
                meshScale = startScale, size = size, clip = idle.name },
            new ComparisonRecord { name = "water", position = idlePosition,
                meshScale = startScale, size = size, clip = idle.name },
        };
    }

    private void WriteUnityReferences(Camera camera, Camera minimap, TopDownCameraFollow mapFollow, MinimapArrow arrow,
        Animator animator, MainCamera_Action follow, ComparisonRecord[] cases, AnimationClip idle, AnimationClip jump, GameObject water)
    {
        var target = follow.target;
        Vector3 offset = Quaternion.Euler(follow.pitch, follow.yaw, 0) * follow.offset;
        foreach (var sample in cases)
        {
            water.SetActive(sample.name == "water");
            target.position = sample.position;
            target.localScale = Vector3.one * sample.meshScale;
            AnimationClip clip = sample.clip == jump.name ? jump : idle;
            clip.SampleAnimation(animator.gameObject, sample.time);
            camera.transform.position = sample.position + offset;
            camera.orthographicSize = sample.size;
            minimap.transform.position = sample.position + mapFollow.offset;
            arrow.transform.position = sample.position + arrow.offset;
            if (arrow.syncOnlyYRotation)
            {
                Vector3 angle = arrow.transform.eulerAngles;
                arrow.transform.rotation = Quaternion.Euler(angle.x, target.eulerAngles.y, angle.z);
            }
            else
            {
                arrow.transform.rotation = target.rotation;
            }
            RenderReference(camera, 1280, 720, $"reference/unity-{sample.name}.png");
            if (sample.name == "idle")
            {
                RenderReference(minimap, minimap.targetTexture.width, minimap.targetTexture.height, "reference/unity-minimap.png");
            }
        }
    }

    private void RenderReference(Camera camera, int width, int height, string path)
    {
        var render = RenderTexture.GetTemporary(width, height, 24, RenderTextureFormat.ARGB32, RenderTextureReadWrite.sRGB);
        var before = RenderTexture.active;
        var target = camera.targetTexture;
        var rgb = new Texture2D(width, height, TextureFormat.RGB24, false);
        try
        {
            var request = new UniversalRenderPipeline.SingleCameraRequest { destination = render };
            if (RenderPipeline.SupportsRenderRequest(camera, request))
            {
                RenderPipeline.SubmitRenderRequest(camera, request);
            }
            else
            {
                camera.targetTexture = render;
                camera.Render();
            }
            RenderTexture.active = render;
            rgb.ReadPixels(new Rect(0, 0, width, height), 0, 0);
            File.WriteAllBytes(Destination(path), rgb.EncodeToPNG());
        }
        finally
        {
            RenderTexture.active = before;
            camera.targetTexture = target;
            RenderTexture.ReleaseTemporary(render);
            Object.DestroyImmediate(rgb);
        }
    }

    [Serializable] private sealed class VisualRecord
    {
        public string unityVersion;
        public int cameraMask, clearFlags, shadowResolution;
        public float lightIntensity, shadowStrength, shadowBias, shadowNormalBias, shadowDistance, perspectiveFov;
        public bool softShadows;
        public Color clearColor, lightColor, ambientSky, ambientGround;
        public Vector3 lightDirection;
        public SkyRecord sky;
        public LensRecord lens;
        public MinimapRecord minimap;
        public ClothRecord cloth;
        public PoseRecord idle, walk, jump;
        public DrawRecord waterProbe;
        public ComparisonRecord[] cases;
    }
    [Serializable] private sealed class SkyRecord
    {
        public string id, file;
        public int size;
        public Color tint;
        public float exposure, rotation;
    }
    [Serializable] private sealed class LensRecord
    {
        public bool enabled;
        public float intensity, scale = 1;
        public Vector2 axis = Vector2.one, center = new Vector2(0.5f, 0.5f);
    }
    [Serializable] private sealed class MinimapRecord
    {
        public Vector3 offset, arrowOffset, arrowOrigin;
        public Quaternion rotation, arrowRotation;
        public bool orthographic, useMask, arrowOnlyYaw;
        public float fov, near, far, smooth, size, match;
        public int mask, width, height, clearFlags;
        public Color clear;
        public Vector2 canvasSize, anchor, position, dimensions, capturedRect, pivot;
        public Rect uvRect;
        public string[] arrowIds;
        public IconRecord[] icons;
    }
    [Serializable] private sealed class IconRecord
    {
        public string id, texture;
        public int layer;
        public bool srgb;
        public Color color;
        public Vector2[] vertices, uv;
        public Vector4[] localToWorld;
        public int[] triangles;
    }
    [Serializable] private sealed class ClothRecord
    {
        public float[] distances;
        public int sourceCount, rebuildFrames;
        public float maximumVertexDifference, damping, stretching, bending, velocityScale, accelerationScale;
    }
    [Serializable] private sealed class ComparisonRecord
    {
        public string name, clip;
        public Vector3 position;
        public float size, meshScale, time;
    }
}
