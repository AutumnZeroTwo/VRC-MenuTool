using System;
using System.Collections.Generic;
using System.IO;
using UnityEditor;
using UnityEngine;
using VRC.SDK3.Avatars.Components;
using VRC.SDK3.Avatars.ScriptableObjects;
using VRC.SDK3A.Editor;
using VRC.SDKBase.Editor.BuildPipeline;

[CustomEditor(typeof(AutumnMenuExport))]
public sealed class AutumnMenuExportInspector : Editor
{
    public override void OnInspectorGUI()
    {
        var marker = (AutumnMenuExport)target;
        if (!marker.GetComponentInParent<VRCAvatarDescriptor>(true))
            EditorGUILayout.HelpBox("请挂在有 VRC Avatar Descriptor 的模型根对象或其子物体上。", MessageType.Error);
        serializedObject.Update();
        var mode = serializedObject.FindProperty("replacement");
        mode.enumValueIndex = EditorGUILayout.Popup("构建副本的菜单", mode.enumValueIndex,
            new[] { "空菜单", "指定公开菜单" });
        if (mode.enumValueIndex == 1)
        {
            var menu = serializedObject.FindProperty("publicMenu");
            EditorGUILayout.PropertyField(menu, new GUIContent("公开菜单"));
            if (!menu.objectReferenceValue)
                EditorGUILayout.HelpBox("指定菜单不能为空，请使用独立菜单资产。", MessageType.Error);
        }
        EditorGUILayout.PropertyField(serializedObject.FindProperty("fileName"), new GUIContent("文件名（可选）"));
        serializedObject.ApplyModifiedProperties();
        try
        {
            EditorGUILayout.LabelField("构建成功后保存到", EditorStyles.boldLabel);
            EditorGUILayout.SelectableLabel(AutumnMenuBuild.Output(marker), EditorStyles.wordWrappedLabel,
                GUILayout.MinHeight(45));
        }
        catch (Exception e) { EditorGUILayout.HelpBox(e.Message, MessageType.Error); }
        if (GUILayout.Button("设置菜单导出目录")) VrcMenuExporter.ChooseExportFolder();
        EditorGUILayout.HelpBox("仅处理 SDK 构建副本。相同文件名会覆盖旧包。禁用组件后构建将保留原菜单。原参数、动画及其他引用仍可能随模型发布。", MessageType.Info);
    }
}

// Capture the actual SDK build target before NDMF or the SDK strips editor-only components.
public sealed class AutumnMenuRequest : IVRCSDKBuildRequestedCallback
{
    public int callbackOrder => 0;
    public bool OnBuildRequested(VRCSDKRequestedBuildType type) => AutumnMenuBuild.Listen(type);
}

public sealed class AutumnMenuBuild : IVRCSDKPreprocessAvatarCallback
{
    public int callbackOrder => int.MaxValue - 100;

    [MenuItem("零二Tools/模型菜单导出/为选中模型添加构建导出")]
    private static void AddToSelection()
    {
        var selected = Selection.activeGameObject;
        var root = selected ? selected.GetComponentInParent<VRCAvatarDescriptor>(true) : null;
        if (!root || EditorUtility.IsPersistent(root))
        {
            EditorUtility.DisplayDialog("模型菜单导出", "请在场景里选中带有 Avatar Descriptor 的模型。", "好");
            return;
        }
        var marker = root.GetComponentInChildren<AutumnMenuExport>(true);
        if (!marker) marker = Undo.AddComponent<AutumnMenuExport>(root.gameObject);
        Selection.activeGameObject = marker.gameObject;
        EditorGUIUtility.PingObject(marker);
    }

    private static IVRCSdkAvatarBuilderApi builder;
    private static GameObject source;
    private static AutumnMenuExport settings;
    private static string staged, destination;
    private static string setupError;

    public static string Output(AutumnMenuExport marker)
    {
        string name = (marker.fileName ?? "").Trim();
        if (name.Length == 0)
        {
            var descriptor = marker.GetComponentInParent<VRCAvatarDescriptor>(true);
            name = descriptor ? descriptor.name : marker.gameObject.name;
            foreach (char c in Path.GetInvalidFileNameChars()) name = name.Replace(c, '_');
            var id = descriptor ? VrcMenuExporter.BlueprintId(descriptor) : "";
            if (id.Length > 0) name += "-" + id.Substring(5, 8);
        }
        if (name.EndsWith(".avtrmenu", StringComparison.OrdinalIgnoreCase))
            name = Path.GetFileNameWithoutExtension(name);
        if (string.IsNullOrWhiteSpace(name) || name.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0)
            throw new InvalidDataException("文件名无效，请勿包含目录或特殊字符。");
        return Path.Combine(VrcMenuExporter.ExportFolder(), name + ".avtrmenu");
    }

    internal static bool Listen(VRCSDKRequestedBuildType type)
    {
        if (type != VRCSDKRequestedBuildType.Avatar) return true;
        Reset();
        if (!VRCSdkControlPanel.TryGetBuilder<IVRCSdkAvatarBuilderApi>(out builder))
        {
            foreach (var marker in UnityEngine.Object.FindObjectsOfType<AutumnMenuExport>(true))
                if (marker.enabled) return Fail("无法获取 SDK 构建器，请从 VRChat SDK 面板构建。");
            return true;
        }
        builder.OnSdkBuildStart += Start;
        builder.OnSdkBuildSuccess += Success;
        builder.OnSdkBuildError += End;
        builder.OnSdkBuildFinish += End;
        return true;
    }

    private static void Start(object sender, object target)
    {
        source = target as GameObject;
        if (!source) { setupError = "无法识别 SDK 的构建目标。"; return; }
        foreach (var component in source.GetComponentsInChildren<AutumnMenuExport>(true))
        {
            if (!component.enabled) continue;
            if (settings) { setupError = "同一个模型上只能启用一个菜单导出组件。"; return; }
            settings = component;
        }
    }

    private static bool Fail(string reason)
    {
        Debug.LogError("[零二Tools] 菜单导出已阻止构建：" + reason);
        return false;
    }

    private static HashSet<VRCExpressionsMenu> MenuTree(VRCExpressionsMenu root)
    {
        var seen = new HashSet<VRCExpressionsMenu>();
        var stack = new Stack<VRCExpressionsMenu>();
        stack.Push(root);
        while (stack.Count > 0)
        {
            var menu = stack.Pop();
            if (!menu || !seen.Add(menu)) continue;
            foreach (var c in menu.controls)
                if (c != null && c.subMenu) stack.Push(c.subMenu);
        }
        return seen;
    }

    public bool OnPreprocessAvatar(GameObject avatarGameObject)
    {
        if (EditorApplication.isPlayingOrWillChangePlaymode && builder == null) return true;
        if (setupError != null) return Fail(setupError);
        if (!settings || !settings.enabled) return true;
        if (EditorApplication.isPlayingOrWillChangePlaymode) return Fail("请退出播放模式后构建。");
        if (!source || !avatarGameObject || source == avatarGameObject || EditorUtility.IsPersistent(avatarGameObject))
            return Fail("未识别到安全的构建副本。");
        if (staged != null) return Fail("本次构建重复执行了菜单导出。");
        try
        {
            var descriptor = avatarGameObject.GetComponent<VRCAvatarDescriptor>();
            if (!descriptor || !descriptor.expressionsMenu || !descriptor.customExpressions)
                return Fail("请检查合并后的 Expressions Menu 和自定义表情设置。");
            var original = descriptor.expressionsMenu;
            if (original.controls == null || original.controls.Count == 0)
                return Fail("合并后的原菜单为空，为防止覆盖已有导出已取消构建。");
            var replacement = settings.publicMenu;
            if (settings.replacement == AutumnMenuExport.Mode.Custom)
            {
                if (!replacement || !AssetDatabase.Contains(replacement)) return Fail("请指定独立的公开菜单资产。");
                var privateMenus = MenuTree(original);
                var sourceMenu = source.GetComponent<VRCAvatarDescriptor>().expressionsMenu;
                if (sourceMenu) privateMenus.UnionWith(MenuTree(sourceMenu));
                var publicMenus = MenuTree(replacement);
                if (privateMenus.Overlaps(publicMenus)) return Fail("公开菜单引用了原菜单或原子菜单。");
                foreach (var menu in publicMenus)
                    if (menu.controls.Count > 8) return Fail("公开菜单每页最多 8 项。");
            }
            else
            {
                replacement = ScriptableObject.CreateInstance<VRCExpressionsMenu>();
                replacement.name = "PublicMenu";
                replacement.controls = new List<VRCExpressionsMenu.Control>();
            }

            destination = Output(settings);
            Directory.CreateDirectory(Path.GetDirectoryName(destination));
            var id = VrcMenuExporter.BlueprintId(source.GetComponent<VRCAvatarDescriptor>());
            if (id.Length == 0) id = VrcMenuExporter.BlueprintId(descriptor);
            string file = destination + "." + Guid.NewGuid().ToString("N") + ".pending";
            VrcMenuExporter.ExportTo(descriptor, id, file, true);
            staged = file;
            descriptor.expressionsMenu = replacement;
            EditorUtility.SetDirty(descriptor);
            return true;
        }
        catch (Exception e) { return Fail(e.Message); }
    }

    private static void Success(object sender, string bundlePath)
    {
        if (staged == null) return;
        var file = staged;
        staged = null;
        try
        {
            if (File.Exists(destination)) File.Replace(file, destination, null);
            else File.Move(file, destination);
            Debug.Log("[零二Tools] 模型菜单已导出：" + destination);
        }
        catch (Exception e) { Debug.LogError("[零二Tools] 保存失败，可将临时包改为 .avtrmenu：" + file + "，" + e.Message); }
    }

    private static void End(object sender, string message) { Reset(); }

    private static void Reset()
    {
        if (builder != null)
        {
            builder.OnSdkBuildStart -= Start;
            builder.OnSdkBuildSuccess -= Success;
            builder.OnSdkBuildError -= End;
            builder.OnSdkBuildFinish -= End;
        }
        if (staged != null)
        {
            try { File.Delete(staged); }
            catch (Exception e) { Debug.LogWarning("[零二Tools] " + e.Message); }
        }
        builder = null;
        source = null;
        settings = null;
        staged = destination = null;
        setupError = null;
    }
}
