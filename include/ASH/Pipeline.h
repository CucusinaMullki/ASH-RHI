#pragma once

#include "ASH/Types.h"
#include <vector>
#include <cstddef>

namespace ASH
{

class RenderPass;
class DescriptorSetLayout;

//--------------
// Shader module
//--------------

enum class ShaderBytecodeFormat : uint8_t
{
    Unknown,
    SPIRV,
    DXIL
};

struct ShaderBytecode
{
    ShaderBytecodeFormat format = ShaderBytecodeFormat::Unknown;
    const void* data = nullptr;
    std::size_t size = 0;
};

struct ShaderStageDesc
{
    ShaderStage stage = ShaderStage::None;
    ShaderBytecode bytecode{};
    const char* entryPoint = "main";
};

//------------
//Vertex input
//------------

struct VertexAttributeDesc
{
    uint32_t location = 0;
    uint32_t binding = 0;
    Format format = Format::Unknown;
    uint32_t offset = 0;
};

struct VertexBindingDesc
{
    uint32_t binding = 0;
    uint32_t stride = 0;
    bool perInstance = false;
};

struct VertexInputDesc
{
    std::vector<VertexBindingDesc> binding;
    std::vector<VertexAttributeDesc> attributes;
};

//---------------------
// Fix functions states
//---------------------

struct RasterizationState
{
    PolygonMode polygonMode = PolygonMode::Fill;
    CullMode cullMode = CullMode::Back;
    FrontFace frontFace = FrontFace::CounterClockwise;
    float lineWidth = 1.0f;
    bool depthBiasEnable = false;
    float depthBiasConstantFactor = 0.0f;
    float depthBiasSlopeFactor = 0.0f;
};

struct DepthStencilState
{
    bool depthTestEnable = true;
    bool depthWriteEnable = true;
    CompareOp depthCompareOp = CompareOp::Less;
};

struct ColorBlendAttachmentState
{
    bool blendEnable = false;
    BlendFactor srcColorFactor = BlendFactor::One;
    BlendFactor dstColorFactor = BlendFactor::Zero;
    BlendOp colorBlendOp = BlendOp::Add;
    BlendFactor srcAlphaFactor = BlendFactor::One;
    BlendFactor dstAlphaFactor = BlendFactor::Zero;
    BlendOp alphaBlendOp = BlendOp::Add; 
};

struct ColorBlendState
{
    std::vector<ColorBlendAttachmentState> attachments;
};

//-----------------------
// Pipelines descriptions
//-----------------------

struct PushConstantRange
{
    ShaderStage stageFlags = ShaderStage::None;
    uint32_t offset = 0;
    uint32_t size = 0;
};

struct GraphicsPipelineDesc
{
    std::vector<ShaderStageDesc> stages;
    VertexInputDesc vertexInput;
    PrimitiveTopology topology = PrimitiveTopology::TriangleList;
    RasterizationState rasterization;
    DepthStencilState depthStencil;
    ColorBlendState colorBlend;
    RenderPass* renderPass = nullptr;
    std::vector<DescriptorSetLayout*> descriptorSetLayouts;
    std::vector<PushConstantRange> pushConstantRanges;
    const char* debugName = nullptr;
};

struct ComputePipelineDesc
{
    ShaderStageDesc stage;
    std::vector<DescriptorSetLayout*> descriptorSetLayouts;
    std::vector<PushConstantRange> pushConstantRanges;
    const char* debugName = nullptr;
};

enum class PipelineType : uint8_t
{
    Graphics,
    Compute,
};

class Pipeline
{
public:
    virtual ~Pipeline() = default;

    Pipeline(const Pipeline&) = delete;
    Pipeline& operator=(const Pipeline&) = delete;

    [[nodiscard]] virtual PipelineType getType() const = 0;

protected:
    Pipeline() = default;
    
};

}