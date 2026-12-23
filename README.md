# ImGui + OpenGL SVG Viewer

这是一个面向大批量二维/三维图层数据的模块化查看器骨架。当前功能覆盖基础 SVG 解析、文件名高度映射、多图层批量网格构建、OpenGL 3.3 离屏渲染，以及 ImGui 查看器界面。

## 模块划分

| 目录 | 职责 | 主要输出 |
| --- | --- | --- |
| `src/core` | C++ 场景数据、几何类型、相机、网格生成 | `SceneData`、`SceneMesh` |
| `src/svg` | 解析 SVG XML 和路径，不依赖 OpenGL/ImGui | `SceneData` |
| `src/txt` | 解析每行一个空间三角形的 TXT 文件，不依赖 SVG/OpenGL/ImGui | `SceneData` |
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
- 填充颜色形成绘制范围，最终统一通过 `glDrawElements(GL_TRIANGLES, ...)` 绘制。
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
- SVG 导入时将朝下的 Y 转为朝上的世界 Y（`worldY = -svgViewportY`），因此 2D 顶视图与浏览器里的 SVG 朝向一致；TXT 仍使用原始 XYZ 坐标。
- `3D`：围绕图层包围盒中心进行透视观察。
- `3D` 中左键拖动旋转，右键或中键拖动平移，滚轮缩放。
- `2D` 中按住鼠标滚轮（中键）拖动平移，滚轮缩放。
- 每个导入的 SVG 文件都有独立控件，可切换显示状态并调整颜色。
- 每个文件加载时随机生成一种颜色，填充统一使用半透明版本。
- 同一文件内的子路径使用确定性明暗和透明度变化，并在同一填充批次内绘制不透明轮廓，方便辨认相交部分。
- 填充轮廓的每个顶点使用固定 2.5 像素大小的点标记；标记几何合并在同一填充批次内，不会新增独立 path。
- SVG 闭合轮廓沿原始顶点顺序绘制最多 4 个固定像素大小的方向箭头。在 2D 顶视图中沿箭头看一圈，即可区分顺时针和逆时针；箭头与轮廓一起显隐。
- 每个 SVG 文件控件可以展开，并逐条控制该文件中 `path` 元素是否渲染。
- 2D 正交视图会实时显示鼠标位置对应的世界坐标。

默认使用亮色主题，界面右上区域可切换明暗主题。程序启动时不会自动导入文件；`Import SVG files...` 会打开标准 Windows 打开文件窗口，支持单选或多选 SVG，也可以把多个 SVG 文件直接拖入窗口。最后选择的目录会保存并在下次启动时恢复。

`Import SVG / TXT files...`、路径加载、拖放和“加载示例”均采用增量添加：新文件会追加到现有图层列表，已经加载的相同路径会跳过。`Reload` 会重新读取当前文件列表并整体重建场景。

Windows 上也可以用 Arke 导入。点 `Open last folder in Arke` 打开上次导入的目录（没有记录时打开当前目录），在 Arke 中单选或多选文件，再回到查看器点 `Import Arke selection`。只读取 Arke 最近使用的窗口、标签和窗格中的本地 SVG/TXT 文件，支持中文路径，不会打开系统文件选择框。若 Arke 安装在非默认目录，请先手动打开 Arke。

文件列表支持普通点击单选、`Ctrl` 点击多选和 `Shift` 点击连续范围选择。文件操作按钮纵向排列，包括 `Select all files`、`Select none`、`Show selected files`、`Hide selected files` 和 `Delete selected files`。当前批量显示、隐藏和删除只作用于整个文件，不会删除文件内部的单条 path。

## 当前 SVG 支持范围

解析器能够识别 `rect`、`circle`、`ellipse`、`line`、`polyline`、`polygon`、`path` 等元素，但当前业务规则会主动排除 `rect`、`polyline` 和 `circle`。其余元素支持 `M/L/H/V/C/S/Q/T/A/Z` 路径命令、相对命令、`viewBox`、`transform` 和常用样式属性。多边形轮廓随填充绘制，只有有效描边的轮廓以固定 1 像素宽度绘制。

至少有一个有效填充或描边的 path 才会进入场景和 path 控件。开放描边保留原始端点。

当前是查看器基础版本，尚未实现渐变、图案、文本、图片、`<use>`、滤镜和带孔复合路径的严格 `fill-rule`。这些限制集中在 `src/svg` 与 `src/core/MeshBuilder`，不会影响 UI 或 OpenGL 渲染层。

## Triangle TXT 格式

TXT 文件每行包含一个空间三角形的 9 个坐标，依次为三个 `x y z` 点：

```text
x1 y1 z1 x2 y2 z2 x3 y3 z3
```

空行和以 `#` 开头的注释会被忽略，9 个坐标必须使用空格分隔。TXT 文件不设置统一图层深度，直接使用顶点自身的 Z 坐标；文件颜色由程序随机生成。
