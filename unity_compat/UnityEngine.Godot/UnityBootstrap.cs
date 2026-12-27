namespace UnityEngine
{
    // Autoload of imported Unity projects: starts the runtime driver and attaches the scripts of every scene that loads.
    public partial class UnityBootstrap : Godot.Node
    {
        public override void _EnterTree()
        {
            UnityRuntime.EnsureStarted(GetTree());
            UnityScripts.Hook(GetTree());
        }
    }
}
