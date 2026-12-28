using UnityEngine;
using UnityEngine.EventSystems;

// Pointer handlers on a UI object: the test sends synthetic mouse events and checks the counters.
public class DragProbe : MonoBehaviour, IBeginDragHandler, IDragHandler, IEndDragHandler, ISelectHandler, IDeselectHandler, IPointerClickHandler, IScrollHandler
{
    public static int Begins, Drags, Ends, Selects, Deselects, Clicks, Scrolls;
    public static float DragDeltaX;
    public void OnBeginDrag(PointerEventData e) { Begins++; }
    public void OnDrag(PointerEventData e) { Drags++; DragDeltaX += e.delta.x; }
    public void OnEndDrag(PointerEventData e) { Ends++; }
    public void OnSelect(BaseEventData e) { Selects++; }
    public void OnDeselect(BaseEventData e) { Deselects++; }
    public void OnPointerClick(PointerEventData e) { Clicks++; }
    public void OnScroll(PointerEventData e) { Scrolls++; }
}
