using Godot;
public partial class Main : Node
{
    int frames;
    Node3D hero;
    UnityEngine.Animator anim;
    AnimationNodeStateMachinePlayback pb;
    public override void _Ready()
    {
        hero = new Node3D { Name = "Hero" };
        AddChild(hero);
        var player = new AnimationPlayer { Name = "AnimationPlayer" };
        hero.AddChild(player);
        player.RootNode = "..";
        var lib = new AnimationLibrary();
        foreach (var n in new[] { "Idle", "Jump", "Fall" })
        {
            var a = new Animation { Length = 5.0f };
            a.LoopMode = Animation.LoopModeEnum.Linear;
            lib.AddAnimation(n, a);
        }
        player.AddAnimationLibrary("", lib);
        var vars = new AnimatorVariables { Name = "AnimatorVariables" };
        hero.AddChild(vars);
        vars.SetValue("Is Moving", false);
        vars.SetValue("speed", 0.0);
        vars.SetValue("jump", false);
        var sm = new AnimationNodeStateMachine();
        foreach (var n in new[] { "Idle", "Jump", "Fall" }) sm.AddNode(n, new AnimationNodeAnimation { Animation = n });
        AnimationNodeStateMachineTransition T(string expr)
        {
            var t = new AnimationNodeStateMachineTransition { AdvanceMode = AnimationNodeStateMachineTransition.AdvanceModeEnum.Auto, SwitchMode = AnimationNodeStateMachineTransition.SwitchModeEnum.Immediate, AdvanceExpression = expr };
            return t;
        }
        sm.AddTransition("Start", "Idle", new AnimationNodeStateMachineTransition { AdvanceMode = AnimationNodeStateMachineTransition.AdvanceModeEnum.Auto });
        sm.AddTransition("Idle", "Jump", T("jump"));
        sm.AddTransition("Jump", "Fall", T("speed > 1.5"));
        sm.AddTransition("Fall", "Idle", T("not Is_Moving"));
        vars.AddTransitionInfo("Start", "Idle", new string[0]);
        vars.AddTransitionInfo("Idle", "Jump", new[] { "jump" });
        vars.AddTransitionInfo("Jump", "Fall", new string[0]);
        vars.AddTransitionInfo("Fall", "Idle", new string[0]);
        var tree = new AnimationTree { Name = "AnimationTree" };
        hero.AddChild(tree);
        tree.AnimPlayer = "../AnimationPlayer";
        tree.TreeRoot = sm;
        tree.AdvanceExpressionBaseNode = "../AnimatorVariables";
        tree.Active = true;
        anim = UnityEngine.GameObject.FromNode(hero).GetComponent<UnityEngine.Animator>();
        GD.Print("animator found: ", anim != null, " has speed: ", anim.HasParameter("speed"), " Is Moving: ", anim.HasParameter("Is Moving"));
        pb = (AnimationNodeStateMachinePlayback)tree.Get("parameters/playback");
    }
    string State() => pb.GetCurrentNode();
    public override void _Process(double delta)
    {
        frames++;
        if (frames == 3) { GD.Print("f3 state=", State()); anim.SetFloat("speed", 3f); anim.SetBool("Is Moving", true); }
        if (frames == 6) { GD.Print("f6 (no trigger yet) state=", State()); anim.SetTrigger("jump"); GD.Print("trigger set: ", anim.GetBool("jump")); }
        if (frames == 8) GD.Print("f8 state=", State(), " trigger now: ", anim.GetBool("jump"), " (consumed by transition)");
        if (frames == 12) { GD.Print("f12 state=", State()); anim.SetFloat("speed", 0f); anim.SetBool("Is Moving", false); anim.SetTrigger("jump"); anim.ResetTrigger("jump"); GD.Print("after ResetTrigger: ", anim.GetBool("jump")); }
        if (frames == 16) { GD.Print("f16 state=", State()); GetTree().Quit(); }
    }
}
