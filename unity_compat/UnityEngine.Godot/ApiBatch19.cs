// Gaps found by the PC run of a real project (Animator members that scripts of the Feel/MoreMountains packages and card scripts call).
using System.Collections.Generic;

namespace UnityEngine
{
    public struct AnimatorClipInfo
    {
        public AnimationClip clip { get; internal set; }
        public float weight { get; internal set; }
    }

    public partial class Animator
    {
        public AnimatorCullingMode cullingMode { get; set; }
        public AnimatorControllerParameter GetParameter(int index) => parameters[index];

        public void CrossFade(string stateName, float normalizedTransitionDuration, int layer, float normalizedTimeOffset, float normalizedTransitionTime, bool unused) => PlayState(stateName, layer);
        public void CrossFade(int stateHashName, float normalizedTransitionDuration, int layer, float normalizedTimeOffset, float normalizedTransitionTime) => Play(stateHashName, layer);
        public void CrossFadeInFixedTime(string stateName, float fixedTransitionDuration, int layer, float fixedTimeOffset, float normalizedTransitionTime) => PlayState(stateName, layer);
        public void CrossFadeInFixedTime(int stateHashName, float fixedTransitionDuration, int layer, float fixedTimeOffset, float normalizedTransitionTime) => Play(stateHashName, layer);
        public void PlayInFixedTime(string stateName) => PlayState(stateName, -1);
        public void PlayInFixedTime(string stateName, int layer) => PlayState(stateName, layer);
        public void PlayInFixedTime(string stateName, int layer, float fixedTime) => PlayState(stateName, layer);
        public void PlayInFixedTime(int stateNameHash) => Play(stateNameHash);
        public void PlayInFixedTime(int stateNameHash, int layer) => Play(stateNameHash, layer);
        public void PlayInFixedTime(int stateNameHash, int layer, float fixedTime) => Play(stateNameHash, layer);

        // The clip the state of a layer plays (a blend space reports the clip of its first point with the weight 1).
        public AnimatorClipInfo[] GetCurrentAnimatorClipInfo(int layerIndex)
        {
            var pb = PlaybackOf(layerIndex);
            var machine = MachineOf(layerIndex);
            if (pb == null || machine == null) return new AnimatorClipInfo[0];
            string cur = pb.GetCurrentNode();
            if (string.IsNullOrEmpty(cur) || !machine.HasNode(cur)) return new AnimatorClipInfo[0];
            var node = machine.GetNode(cur);
            string clipName = null;
            if (node is Godot.AnimationNodeAnimation an) clipName = an.Animation;
            else if (node is Godot.AnimationNodeBlendSpace2D b2 && b2.GetBlendPointCount() > 0) clipName = (b2.GetBlendPointNode(0) as Godot.AnimationNodeAnimation)?.Animation;
            else if (node is Godot.AnimationNodeBlendSpace1D b1 && b1.GetBlendPointCount() > 0) clipName = (b1.GetBlendPointNode(0) as Godot.AnimationNodeAnimation)?.Animation;
            if (clipName == null) return new AnimatorClipInfo[0];
            var clip = new AnimationClip { name = clipName, length = (float)pb.GetCurrentLength() };
            return new[] { new AnimatorClipInfo { clip = clip, weight = 1f } };
        }
        public void GetCurrentAnimatorClipInfo(int layerIndex, List<AnimatorClipInfo> clips) { clips.Clear(); clips.AddRange(GetCurrentAnimatorClipInfo(layerIndex)); }
        public AnimatorClipInfo[] GetNextAnimatorClipInfo(int layerIndex) => new AnimatorClipInfo[0];
        public int GetCurrentAnimatorClipInfoCount(int layerIndex) => GetCurrentAnimatorClipInfo(layerIndex).Length;
    }
}
