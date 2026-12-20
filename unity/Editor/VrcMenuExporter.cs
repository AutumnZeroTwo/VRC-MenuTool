// VRChat 菜单导出器
// 放到 Unity 工程的 Assets/Editor/ 目录下，菜单栏 零二Tools → 模型菜单导出 → 导出 VRChat 菜单包
// 与 Gesture Manager 使用同一个入口：VRCAvatarDescriptor.expressionsMenu

using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Text;
using System.Text.RegularExpressions;
using UnityEditor;
using UnityEngine;
using VRC.SDK3.Avatars.Components;
using VRC.SDK3.Avatars.ScriptableObjects;

public static class VrcMenuExporter
{
    private static readonly List<string> Failures = new List<string>();

    private static string FolderSetting
    {
        get
        {
            return Path.Combine(System.Environment.GetFolderPath(System.Environment.SpecialFolder.LocalApplicationData),
                "VRC-MenuTool", "VRC-MenuTool", "export-folder.txt");
        }
    }

    internal static string ExportFolder()
    {
        if (File.Exists(FolderSetting))
        {
            string folder = File.ReadAllText(FolderSetting, Encoding.UTF8).Trim();
            if (Path.IsPathRooted(folder)) return folder;
        }
        return Path.Combine(System.Environment.GetFolderPath(System.Environment.SpecialFolder.MyDocuments),
            "VRC-MenuTool", "Menus");
    }

    [MenuItem("零二Tools/模型菜单导出/设置 VRChat 菜单导出目录")]
    public static void ChooseExportFolder()
    {
        try
        {
            string dir = EditorUtility.OpenFolderPanel("菜单导出目录（与 VRC-MenuTool 共用）", ExportFolder(), "");
            if (string.IsNullOrEmpty(dir)) return;
            Directory.CreateDirectory(Path.GetDirectoryName(FolderSetting));
            string temp = FolderSetting + "." + System.Guid.NewGuid().ToString("N");
            try
            {
                File.WriteAllText(temp, Path.GetFullPath(dir), new UTF8Encoding(false));
                if (File.Exists(FolderSetting)) File.Replace(temp, FolderSetting, null);
                else File.Move(temp, FolderSetting);
            }
            finally { if (File.Exists(temp)) File.Delete(temp); }
        }
        catch (System.Exception e) { EditorUtility.DisplayDialog("无法保存导出目录", e.Message, "好"); }
    }

    internal static string BlueprintId(VRCAvatarDescriptor descriptor)
    {
        var pipeline = descriptor.GetComponent<VRC.Core.PipelineManager>();
        string id = pipeline == null ? "" : (pipeline.blueprintId ?? "").Trim();
        System.Guid guid;
        return id.StartsWith("avtr_", System.StringComparison.OrdinalIgnoreCase)
            && System.Guid.TryParseExact(id.Substring(5), "D", out guid) && guid != System.Guid.Empty
            ? "avtr_" + guid.ToString("D") : "";
    }

    [MenuItem("零二Tools/模型菜单导出/导出 VRChat 菜单包")]
    public static void ExportMenu()
    {
        var descriptor = FindDescriptor();
        if (descriptor == null)
        {
            EditorUtility.DisplayDialog("导出失败", "场景里没找到 VRCAvatarDescriptor", "好");
            return;
        }

        if (descriptor.expressionsMenu == null)
        {
            EditorUtility.DisplayDialog("导出失败", "这个模型的 expressionsMenu 是空的", "好");
            return;
        }

        string blueprint = BlueprintId(descriptor);
        string output;
        try
        {
            string dir = ExportFolder();
            Directory.CreateDirectory(dir);
            string name = CleanName(descriptor.gameObject);
            foreach (char c in Path.GetInvalidFileNameChars()) name = name.Replace(c, '_');
            if (string.IsNullOrWhiteSpace(name)) name = "菜单";
            if (blueprint.Length > 0) name += "-" + blueprint.Substring(5, 8);
            output = EditorUtility.SaveFilePanel("导出 VRChat 菜单包", dir, name, "avtrmenu");
        }
        catch (System.Exception e)
        {
            EditorUtility.DisplayDialog("请重新设置菜单导出目录", e.Message, "好");
            return;
        }
        if (string.IsNullOrEmpty(output)) return;
        if (!output.EndsWith(".avtrmenu", System.StringComparison.OrdinalIgnoreCase))
            output = Path.ChangeExtension(output, "avtrmenu");
        try { ExportTo(descriptor, blueprint, output, false); }
        catch (System.Exception e) { EditorUtility.DisplayDialog("导出失败", e.Message, "好"); }
    }

    internal static void ExportTo(VRCAvatarDescriptor descriptor, string blueprint, string output, bool automatic)
    {
        string temp = output + "." + System.Guid.NewGuid().ToString("N") + ".tmp";
        try
        {
            var textures = new Dictionary<string, Texture2D>();
            Failures.Clear();
            var paramTypes = CollectParamTypes(descriptor);
            var root = BuildMenu(descriptor.expressionsMenu, textures, 0);
            var icons = new Dictionary<string, byte[]>();
            foreach (var pair in textures)
            {
                byte[] bytes = LoadPngBytes(pair.Value);
                if (bytes == null || bytes.Length == 0) Failures.Add(pair.Key);
                else icons.Add(pair.Key, bytes);
            }
            if (Failures.Count > 0)
            {
                if (automatic) throw new InvalidDataException("有 " + Failures.Count + " 个图标无法编码，已取消构建。");
                Debug.LogWarning("未能编码的图标 " + string.Join(", ", Failures));
                if (!EditorUtility.DisplayDialog("图标缺失", Failures.Count + " 个图标无法导出，继续生成菜单包？", "继续", "取消")) return;
            }
            WritePackage(temp, ToJson(root, blueprint), ToParamsJson(paramTypes), icons);
            if (File.Exists(output)) File.Replace(temp, output, null);
            else File.Move(temp, output);
            if (automatic) return;
            AssetDatabase.Refresh();
            EditorUtility.DisplayDialog("导出完成", string.Format("菜单 {0} 项，图标 {1} 个，参数 {2} 个\n{3}",
                root.controls.Count, icons.Count, paramTypes.Count, blueprint.Length > 0 ? blueprint : "没有蓝图 ID，请在应用中手动绑定", output), "好");
        }
        finally
        {
            if (File.Exists(temp)) File.Delete(temp);
        }
    }

    // v1: gzip, UTF-8 fields with little-endian byte counts. No filesystem paths.
    private static void WritePackage(string path, string menu, string types, Dictionary<string, byte[]> icons)
    {
        using (var file = new FileStream(path, FileMode.CreateNew, FileAccess.Write))
        using (var gzip = new GZipStream(file, System.IO.Compression.CompressionLevel.Optimal))
        using (var writer = new BinaryWriter(gzip))
        {
            writer.Write(Encoding.ASCII.GetBytes("AVTRMENU1"));
            long total = 13;
            WriteField(writer, Encoding.UTF8.GetBytes(menu), ref total);
            WriteField(writer, Encoding.UTF8.GetBytes(types), ref total);
            if (icons.Count > 4096) throw new InvalidDataException("图标超过 4096 个");
            writer.Write(icons.Count);
            foreach (var pair in icons)
            {
                WriteField(writer, Encoding.UTF8.GetBytes(pair.Key), ref total);
                WriteField(writer, pair.Value, ref total);
            }
        }
    }

    private static void WriteField(BinaryWriter writer, byte[] data, ref long total)
    {
        total += 4L + data.Length;
        if (data.Length == 0 || data.Length > 32 * 1024 * 1024 || total > 256 * 1024 * 1024)
            throw new InvalidDataException("菜单资源为空或超出限制（单项 32 MB，总计 256 MB）");
        writer.Write(data.Length);
        writer.Write(data);
    }

    private static string CleanName(Object asset)
    {
        if (asset == null) return "";
        return Regex.Replace(asset.name, @"\s*\(Clone\)|\s*\(Instance\)", "").Trim();
    }

    private static Dictionary<string, string> CollectParamTypes(VRCAvatarDescriptor descriptor)
    {
        var map = new Dictionary<string, string>();
        var parameters = descriptor.expressionParameters;
        if (parameters == null) return map;
        foreach (var parameter in parameters.parameters)
        {
            if (parameter == null || string.IsNullOrEmpty(parameter.name)) continue;
            map[parameter.name] = MapValueType(parameter.valueType);
        }
        return map;
    }

    private static string MapValueType(VRCExpressionParameters.ValueType type)
    {
        switch (type)
        {
            case VRCExpressionParameters.ValueType.Int: return "int";
            case VRCExpressionParameters.ValueType.Float: return "float";
            case VRCExpressionParameters.ValueType.Bool: return "bool";
            default: return "unknown";
        }
    }

    private static string ToParamsJson(Dictionary<string, string> paramTypes)
    {
        var sb = new StringBuilder("{\n");
        bool first = true;
        foreach (var pair in paramTypes)
        {
            if (!first) sb.Append(",\n");
            first = false;
            sb.Append(" ").Append(Quote(pair.Key)).Append(": ").Append(Quote(pair.Value));
        }
        sb.Append("\n}");
        return sb.ToString();
    }

    private static VRCAvatarDescriptor FindDescriptor()
    {
        var selected = Selection.activeGameObject;
        if (selected != null)
        {
            var own = selected.GetComponentInParent<VRCAvatarDescriptor>();
            if (own != null) return own;
        }
        return Object.FindObjectOfType<VRCAvatarDescriptor>();
    }

    private static MenuNode BuildMenu(VRCExpressionsMenu menu, Dictionary<string, Texture2D> icons, int depth)
    {
        var node = new MenuNode { name = menu.name };
        if (depth > 32) throw new InvalidDataException("菜单嵌套超过 32 层，请检查循环引用。");

        foreach (var control in menu.controls)
        {
            node.controls.Add(BuildControl(control, icons, depth));
        }
        return node;
    }

    private static ControlNode BuildControl(VRCExpressionsMenu.Control control, Dictionary<string, Texture2D> icons, int depth)
    {
        var node = new ControlNode
        {
            name = control.name ?? "",
            type = MapType(control.type),
            parameter = control.parameter != null ? control.parameter.name : "",
            value = control.value.ToString("0.###", System.Globalization.CultureInfo.InvariantCulture),
            sub_parameters = new List<string>(),
            icon = ""
        };

        if (control.subParameters != null)
        {
            foreach (var sub in control.subParameters)
            {
                if (sub != null && !string.IsNullOrEmpty(sub.name)) node.sub_parameters.Add(sub.name);
            }
        }

        if (control.icon != null)
        {
            string path = AssetDatabase.GetAssetPath(control.icon);
            if (string.IsNullOrEmpty(path))
            {
                string clean = CleanName(control.icon);
                string[] found = AssetDatabase.FindAssets(string.IsNullOrEmpty(clean) ? "t:Texture2D" : clean + " t:Texture2D");
                if (found.Length > 0) path = AssetDatabase.GUIDToAssetPath(found[0]);
            }

            string guid = !string.IsNullOrEmpty(path)
                ? AssetDatabase.AssetPathToGUID(path)
                : "rt_" + control.icon.GetInstanceID();
            if (string.IsNullOrEmpty(guid)) guid = "rt_" + control.icon.GetInstanceID();
            node.icon = guid;
            icons[guid] = control.icon;
        }

        if (control.type == VRCExpressionsMenu.Control.ControlType.SubMenu && control.subMenu != null)
        {
            node.sub = BuildMenu(control.subMenu, icons, depth + 1);
        }
        return node;
    }

    private static string MapType(VRCExpressionsMenu.Control.ControlType type)
    {
        switch (type)
        {
            case VRCExpressionsMenu.Control.ControlType.Button: return "button";
            case VRCExpressionsMenu.Control.ControlType.Toggle: return "toggle";
            case VRCExpressionsMenu.Control.ControlType.SubMenu: return "submenu";
            case VRCExpressionsMenu.Control.ControlType.RadialPuppet: return "radial";
            case VRCExpressionsMenu.Control.ControlType.TwoAxisPuppet: return "twoaxis";
            case VRCExpressionsMenu.Control.ControlType.FourAxisPuppet: return "fouraxis";
            default: return "unknown";
        }
    }

    private static byte[] LoadPngBytes(Texture2D texture)
    {
        try
        {
            if (texture.isReadable)
            {
                byte[] encoded = texture.EncodeToPNG();
                if (encoded != null && encoded.Length > 0) return encoded;
            }
        }
        catch { }

        string path = AssetDatabase.GetAssetPath(texture);
        string ext = Path.GetExtension(path).ToLowerInvariant();
        if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".tga")
        {
            try { return File.ReadAllBytes(path); } catch { }
        }

        try { return RenderToPng(texture); } catch { }
        return null;
    }

    private static byte[] RenderToPng(Texture2D texture)
    {
        int width = Mathf.Max(1, texture.width);
        int height = Mathf.Max(1, texture.height);
        var target = RenderTexture.GetTemporary(width, height, 0, RenderTextureFormat.ARGB32, RenderTextureReadWrite.sRGB);
        var previous = RenderTexture.active;
        Texture2D readable = null;
        try
        {
            Graphics.Blit(texture, target);
            RenderTexture.active = target;
            readable = new Texture2D(width, height, TextureFormat.RGBA32, false);
            readable.ReadPixels(new Rect(0, 0, width, height), 0, 0);
            readable.Apply();
            return readable.EncodeToPNG();
        }
        finally
        {
            RenderTexture.active = previous;
            RenderTexture.ReleaseTemporary(target);
            if (readable != null) Object.DestroyImmediate(readable);
        }
    }

    private static string ToJson(MenuNode node, string blueprint)
    {
        var sb = new StringBuilder();
        WriteMenu(sb, node, blueprint);
        return sb.ToString();
    }

    private static void WriteMenu(StringBuilder sb, MenuNode node, string blueprint = "")
    {
        sb.Append("{\n");
        if (!string.IsNullOrEmpty(blueprint))
            sb.Append(" \"blueprintId\": ").Append(Quote(blueprint)).Append(",\n");
        sb.Append(" \"name\": ").Append(Quote(node.name)).Append(",\n \"controls\": [");
        for (int i = 0; i < node.controls.Count; i++)
        {
            sb.Append(i > 0 ? ",\n" : "\n");
            WriteControl(sb, node.controls[i]);
        }
        sb.Append("\n ]\n}");
    }

    private static void WriteControl(StringBuilder sb, ControlNode node)
    {
        sb.Append("  {\n");
        sb.Append("   \"name\": ").Append(Quote(node.name)).Append(",\n");
        sb.Append("   \"type\": ").Append(Quote(node.type)).Append(",\n");
        sb.Append("   \"parameter\": ").Append(Quote(node.parameter)).Append(",\n");
        sb.Append("   \"value\": ").Append(Quote(node.value)).Append(",\n");
        sb.Append("   \"icon\": ").Append(Quote(node.icon)).Append(",\n");
        sb.Append("   \"sub_parameters\": [");
        for (int i = 0; i < node.sub_parameters.Count; i++)
        {
            if (i > 0) sb.Append(", ");
            sb.Append(Quote(node.sub_parameters[i]));
        }
        sb.Append("]");
        if (node.sub != null)
        {
            sb.Append(",\n   \"sub\": ");
            WriteMenu(sb, node.sub);
        }
        sb.Append("\n  }");
    }

    private static string Quote(string text)
    {
        if (text == null) text = "";
        var sb = new StringBuilder("\"");
        foreach (char c in text)
        {
            switch (c)
            {
                case '"': sb.Append("\\\""); break;
                case '\\': sb.Append("\\\\"); break;
                case '\n': sb.Append("\\n"); break;
                case '\r': sb.Append("\\r"); break;
                case '\t': sb.Append("\\t"); break;
                default:
                    if (c < 32) sb.Append("\\u").Append(((int)c).ToString("x4"));
                    else sb.Append(c);
                    break;
            }
        }
        sb.Append("\"");
        return sb.ToString();
    }

    private class MenuNode
    {
        public string name = "";
        public List<ControlNode> controls = new List<ControlNode>();
    }

    private class ControlNode
    {
        public string name = "";
        public string type = "unknown";
        public string parameter = "";
        public string value = "0";
        public string icon = "";
        public List<string> sub_parameters = new List<string>();
        public MenuNode sub;
    }
}
