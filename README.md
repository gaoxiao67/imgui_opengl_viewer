# ImGui + OpenGL SVG Viewer

这是一个面向大批量二维/三维图层数据的模块化查看器骨架。当前功能覆盖基础 SVG 解析、文件名高度映射、多图层批量网格构建、OpenGL 3.3 离屏渲染，以及 ImGui 查看器界面。

## 模块划分

| 目录 | 职责 | 主要输出 |
| --- | --- | --- |
| `src/core` | C++ 场景数据、几何类型、相机、网格生成 | `SceneData`、`SceneMesh` |
| `src/svg` | 解析 SVG XML 和路径，不依赖 OpenGL/ImGui | `SceneData` |
| `src/render` | 管理 OpenGL 缓冲、着色器、线段/三角批次、默认帧缓冲直绘 | 矢量绘制结果 |
| `src/ui` | 只组织 ImGui 界面并产生交互命令 | `UiActions` |
| `src/platform` | 平台相关入口，当前提供 Windows 多选 SVG 文件对话框 | 文件路径列表 |
| `src/app` | 装配各模块、管理加载流程和帧循环 | 可执行程序 |
| `assets` | 着色器和示例 SVG | 运行时资源 |

`core` 不引用 OpenGL、ImGui 或 XML 库。`render` 只消费 `SceneMesh`，不解析 SVG。`ui` 不直接操作场景，只输出加载、平移和缩放请求。

## 构建

首次配置会下载 GLFW、GLEW、Dear ImGui 和 tinyxml2：

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
.\build\bin\imgui_opengl_viewer.exe
```

也可以把 SVG 路径作为第一个参数传入：

```powershell
.\build\bin\imgui_opengl_viewer.exe .\assets\samples\example.svg
```

## 当前性能结构

- 解析和网格化在加载时完成，帧循环不重新构建路径。
- 所有形状共享一个 VAO、VBO 和 32 位索引缓冲。
- 颜色/描边状态形成绘制范围，渲染时按范围调用 `glDrawElements`。
- 每个批次保存包围盒，绘制前按当前相机可见区域裁剪。
- 场景上传后使用 `GL_STATIC_DRAW`，只有重新加载文件才上传几何。
- 默认帧缓冲启用 8 倍多重采样，OpenGL 线宽固定为 `1.0f`。
- 场景直接绘制到窗口，不经过 FBO 色彩纹理或 ImGui 图片控件。
- 3D 使用紧凑的近远裁剪面和逐文件深度偏移；半透明填充不写入深度，避免临近表面闪烁。

后续可以在此结构上增加索引重排、图层、实例化、GPU 端曲线细分或分块流式加载。

## 图层高度与视角

SVG 文件名中的 `depth-` 数值会作为该图层的 Z 高度，例如：

```text
layer_128-depth-60.20.svg  ->  z = 60.2
layer_129-depth-72.00.svg  ->  z = 72.0
```

一次导入多个 SVG 时会按高度从小到大排序并组合到同一批 GPU 缓冲中：

- `2D`：从世界坐标 Z 轴正方向观察，使用正交投影。
- `3D`：围绕图层包围盒中心进行透视观察。
- `3D` 中左键拖动旋转，右键或中键拖动平移，滚轮缩放。
- `2D` 中按住鼠标滚轮（中键）拖动平移，滚轮缩放。
- 每个导入的 SVG 文件都有独立控件，可切换显示状态并调整颜色。
- 每个文件加载时随机生成一种颜色，线条不透明，填充统一使用该颜色的 50% 透明度。
- 同一文件内的子路径使用确定性明暗和透明度变化，并自动绘制轮廓，方便辨认重叠层次。
- 2D 正交视图会实时显示鼠标位置对应的世界坐标。

默认使用亮色主题，界面右上区域可切换明暗主题。程序启动时不会自动导入文件；`Import SVG files...` 会打开标准 Windows 打开文件窗口，支持单选或多选 SVG，也可以把多个 SVG 文件直接拖入窗口。最后选择的目录会保存并在下次启动时恢复。

`Import SVG files...`、路径加载、拖放和“加载示例”均采用增量添加：新文件会追加到现有图层列表，已经加载的相同路径会跳过。`Reload` 会重新读取当前文件列表并整体重建场景。

## 当前 SVG 支持范围

解析器能够识别 `rect`、`circle`、`ellipse`、`line`、`polyline`、`polygon`、`path` 等元素，但当前业务规则会主动排除 `rect`、`polyline` 和 `circle`。其余元素支持 `M/L/H/V/C/S/Q/T/A/Z` 路径命令、相对命令、`viewBox`、`transform` 和常用颜色/描边属性。

当前是查看器基础版本，尚未实现渐变、图案、文本、图片、`<use>`、滤镜和带孔复合路径的严格 `fill-rule`。这些限制集中在 `src/svg` 与 `src/core/MeshBuilder`，不会影响 UI 或 OpenGL 渲染层。
