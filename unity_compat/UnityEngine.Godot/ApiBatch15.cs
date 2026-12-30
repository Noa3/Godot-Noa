using System;
using System.Collections.Generic;

// Interfaces and base classes that scripts of real projects implement: serialization callbacks, animator state behaviours and the
// Input System's generated action collections.
namespace UnityEngine
{
    // OnAfterDeserialize runs after the serialized fields of a script or asset were injected (the import's own deserialisation).
    public interface ISerializationCallbackReceiver
    {
        void OnBeforeSerialize();
        void OnAfterDeserialize();
    }
}

namespace UnityEngine
{
    // A script attached to an animator state. The importer does not run the state machine of Unity, so the callbacks are
    // available to call by hand; Animator.Play events do not reach them.
    public abstract class StateMachineBehaviour : ScriptableObject
    {
        public virtual void OnStateEnter(Animator animator, AnimatorStateInfo stateInfo, int layerIndex) { }
        public virtual void OnStateUpdate(Animator animator, AnimatorStateInfo stateInfo, int layerIndex) { }
        public virtual void OnStateExit(Animator animator, AnimatorStateInfo stateInfo, int layerIndex) { }
        public virtual void OnStateMove(Animator animator, AnimatorStateInfo stateInfo, int layerIndex) { }
        public virtual void OnStateIK(Animator animator, AnimatorStateInfo stateInfo, int layerIndex) { }
        public virtual void OnStateMachineEnter(Animator animator, int stateMachinePathHash) { }
        public virtual void OnStateMachineExit(Animator animator, int stateMachinePathHash) { }
    }
}

namespace UnityEngine.InputSystem
{
    using UnityEngine.InputSystem.Utilities;

    public interface IInputActionCollection : IDisposable, IEnumerable<InputAction>
    {
        InputBinding? bindingMask { get; set; }
        ReadOnlyArray<InputDevice>? devices { get; set; }
        ReadOnlyArray<InputControlScheme> controlSchemes { get; }
        bool Contains(InputAction action);
        void Enable();
        void Disable();
    }

    public interface IInputActionCollection2 : IInputActionCollection
    {
        IEnumerable<InputBinding> bindings { get; }
        InputAction FindAction(string actionNameOrId, bool throwIfNotFound = false);
        int FindBinding(InputBinding mask, out InputAction action);
    }
}
