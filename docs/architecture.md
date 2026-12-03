# Architecture

## Dependency direction

```text
app
├── svg ──────> core
├── txt ──────> core
├── render ───> core
└── ui ──────> core

svg  -> tinyxml2
txt  -> core only
render -> GLEW / OpenGL
ui -> Dear ImGui
app -> GLFW / all modules
```

依赖方向固定为应用层向下调用。`core` 不依赖第三方图形或文档框架，因此可以用于命令行转换器、测试程序或以后新增的其他渲染后端。

## Data flow

```text
SVG file
  -> SvgParser
  -> SceneData (generic contours + paint + file-name depth)
  -> MeshBuilder
  -> SceneMesh (XYZ vertices + 32-bit indices + draw ranges)
  -> ViewCamera (2D orthographic or 3D perspective matrix)
  -> BatchRenderer
  -> default multisampled framebuffer
  -> ImGui overlay
```

界面动作走另一条路径：

```text
ImGui input
  -> UiActions
  -> Application
  -> SVG load / Camera2D update / renderer upload
```

UI 不直接修改场景或 OpenGL 对象。这样后续把加载放到后台线程、增加撤销/重做，或替换 ImGui 页面时，不需要改动 SVG 和 OpenGL 模块。

每个 SVG 文件对应一个 `LayerAppearance`。渲染时按 `DrawBatch::layerIndex` 跳过隐藏文件，并通过颜色 uniform 覆盖填充颜色；原始 SVG 数据和 GPU 顶点缓冲保持不变。

## Large-data extension points

1. `SvgParser` 当前返回扁平轮廓。超大数据可以先在 `core` 中增加 chunk/section 标识，再按空间分块上传。
2. `SceneMesh` 已有批次包围盒。后续可按网格分块做 CPU 裁剪，或改为 GPU indirect draw。
3. 需要更少 draw call 时，可以在 `MeshBuilder` 中按颜色合并填充几何，同时保留元素类型和逐 path 可见性信息。
4. 需要更高曲线质量时，可以保留原始路径指令，在 GPU 端做曲线细分；当前实现为了快速查看而在加载阶段扁平化。
5. 需要同一进程展示多个独立作品时，可以再增加文档容器；当前的多 SVG 组合按同一作品的图层处理。

当前已按图层容器实现多 SVG 组合：文件名 `depth-<value>` 会在 SVG 解析阶段写入 `SceneData::depth`，网格构建阶段写入顶点 Z 坐标。`Application` 按高度排序后一次上传，因此切换 2D/3D 不会重建几何。

## Resource ownership

- `SvgParser` 只产生值类型数据。
- `SceneMesh` 拥有 CPU 侧几何。
- `BatchRenderer` 拥有 shader/VAO/VBO/EBO。
- 场景视口使用默认帧缓冲，不创建 FBO 或色彩纹理。
- `Application` 控制 OpenGL 上下文生命周期。

所有 OpenGL 资源必须在窗口上下文仍然有效时释放；`Application::shutdown()` 明确了释放顺序。
