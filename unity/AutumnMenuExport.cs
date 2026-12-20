using UnityEngine;
using VRC.SDK3.Avatars.ScriptableObjects;

[AddComponentMenu("零二Tools/模型菜单导出")]
[DisallowMultipleComponent]
public sealed class AutumnMenuExport : MonoBehaviour, VRC.SDKBase.IEditorOnly
{
    public enum Mode { Empty, Custom }
    public Mode replacement;
    public VRCExpressionsMenu publicMenu;
    public string fileName = "";
}
