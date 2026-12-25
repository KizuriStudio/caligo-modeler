#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "caligo/scene.hpp"

namespace caligo {

// Socket indices shared by the graph evaluator and the app node editor.
namespace mat_socket {
inline constexpr int kOutputSurface = 0;
inline constexpr int kPrincipledBaseColor = 0;
inline constexpr int kPrincipledMetallic = 1;
inline constexpr int kPrincipledRoughness = 2;
inline constexpr int kPrincipledEmissionColor = 3;
inline constexpr int kPrincipledEmissionStrength = 4;
inline constexpr int kPrincipledAlpha = 5;
inline constexpr int kPrincipledNormal = 6;
inline constexpr int kPrincipledOcclusion = 7;
inline constexpr int kImageVector = 0;
inline constexpr int kImageColor = 0;
inline constexpr int kImageAlpha = 1;
inline constexpr int kUvMapVector = 0;
inline constexpr int kMappingVector = 0;
inline constexpr int kMixFac = 0;
inline constexpr int kMixA = 1;
inline constexpr int kMixB = 2;
inline constexpr int kRampFac = 0;
inline constexpr int kRampColor = 1;
inline constexpr int kMathA = 0;
inline constexpr int kMathB = 1;
inline constexpr int kBumpHeight = 0;
inline constexpr int kBumpStrength = 1;
inline constexpr int kNormalMapColor = 0;
inline constexpr int kNormalMapStrength = 1;
}  // namespace mat_socket

enum class ProceduralTexture : int {
  Noise = 0,
  Voronoi = 1,
  Wave = 2,
  Checker = 3,
  Gradient = 4,
  Musgrave = 5,
  FractalNoise = 6
};

inline constexpr int kMaxProceduralTexture = 6;
inline constexpr int kProceduralImageSize = 256;

// Node helpers.
MaterialNode MakeMaterialNode(MaterialNodeType type, int id, float x = 0.0f, float y = 0.0f);
void CreateDefaultMaterialGraph(Material& material);
int FindMaterialNode(const Material& material, int id);
bool IsMaterialGraphValid(const Material& material);

// Evaluates the node graph and writes the effective renderer fields into the
// material. Graph nodes and links are preserved. prefix namespaces baked images
// (usually "o<object>_s<slot>") so every slot keeps its own cache entries.
bool CompileMaterialGraph(DocumentState& state, Material& material, const std::string& prefix);

// Procedural texture generation into raw RGBA (kRawImageMime) bytes.
std::vector<uint8_t> GenerateProceduralTexture(int kind, int width, int height, int seed, float scale, Vec3 colorA,
                                               Vec3 colorB);

// Utility used by the renderer and the paint/bake stage.
bool SampleImageAsset(const std::vector<ImageAsset>& images, int imageIndex, float u, float v, Vec3* rgb,
                      float* alpha);

}  // namespace caligo
