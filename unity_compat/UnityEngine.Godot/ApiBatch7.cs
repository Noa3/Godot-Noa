// Support for the stubs the script build leaves behind for scripts that did not compile: the declarations stay so other
// scripts still build, and a call into a stub warns once and does nothing.
using System.Collections.Generic;

namespace UnityEngine
{
    public static class UnityStub
    {
        static readonly HashSet<string> seen = new HashSet<string>();

        // For API that exists only so scripts compile: says once that the call does nothing (IMGUI, CommandBuffer, ...).
        public static void NoOp(string area)
        {
            lock (seen) { if (!seen.Add("noop:" + area)) return; }
            try { Godot.GD.PushWarning("Unity API not supported yet: " + area + " is accepted but does nothing."); }
            catch (System.Exception) { }
        }

        // Called by the generated bodies of a stub. Warns the first time a member is called.
        public static void Called(string member)
        {
            lock (seen)
            {
                if (!seen.Add(member)) return;
            }
            try { Godot.GD.PushWarning("Unity import: " + member + " was called, but its script did not compile and only its declarations were kept (the call does nothing)."); }
            catch (System.Exception) { }
        }
    }
}
