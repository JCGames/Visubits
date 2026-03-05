namespace Visubits.Core;

/// <summary>
/// Describes the dimensions of the Visubits timeline view.
/// </summary>
public static class Timeline
{
    /// <summary>
    /// The total timeline span.
    /// </summary>
    public static uint GlobalTimeSpan { get; set; } = 1000;

    private static uint _cameraTimeSpan = 1000;
    
    /// <summary>
    /// Describes the total timeline span seen by the camera. (e.g., the camera's field of view)
    /// </summary>
    public static uint CameraTimeSpan
    {
        get => _cameraTimeSpan;
        set
        {
            _cameraTimeSpan = value;
            CameraRatioChanged?.Invoke(_cameraTimeSpan / (double)GlobalTimeSpan);
        }
    }

    private static double _cameraPositionX;

    /// <summary>
    /// Describes the x position of the camera along the timeline.
    /// </summary>
    public static double CameraPositionX
    {
        get => _cameraPositionX;
        set
        {
            _cameraPositionX = Math.Clamp(value, 0, GlobalTimeSpan);
            CameraPositionChanged?.Invoke(_cameraPositionX);
        }
    }

    /// <summary>
    /// This event is called whenever <see cref="CameraTimeSpan"/> changes.
    /// </summary>
    public static event Action<double>? CameraRatioChanged;
    public static event Action<double>? CameraPositionChanged;
    
    /// <summary>
    /// Transforms a timeline positioned coordinate into a screen positioned coordinate. 
    /// </summary>
    /// <param name="timelinePosition"></param>
    /// <param name="actualWidth"></param>
    /// <returns></returns>
    public static double FromTimelineToScreen(ulong timelinePosition, double actualWidth)
    {
        var timeToPixelPositionXRatio = actualWidth / CameraTimeSpan;
        return (timelinePosition - CameraPositionX + (CameraTimeSpan >> 1)) * timeToPixelPositionXRatio;
    }
    
    /// <summary>
    /// Transforms a screen positioned coordinate into a timeline positioned coordinate.
    /// </summary>
    /// <param name="pixelPositionX"></param>
    /// <param name="actualWidth"></param>
    /// <returns></returns>
    public static ulong FromScreenToTimeline(double pixelPositionX, double actualWidth)
    {
        var pixelPositionXToTimeRatio = CameraTimeSpan / actualWidth;
        return (ulong)(pixelPositionX * pixelPositionXToTimeRatio + (CameraPositionX - (CameraTimeSpan >> 1)));
    }
    
    /// <summary>
    /// Positions the camera in the center of the timeline.
    /// </summary>
    public static void CenterCamera()
    {
        CameraPositionX = GlobalTimeSpan >> 1;
    }

    /// <summary>
    /// Transforms the camera's x position by mouseDelta.
    /// </summary>
    /// <param name="mouseDelta"></param>
    /// <param name="actualWidth"></param>
    public static void MoveCameraByMouseDelta(double mouseDelta, double actualWidth)
    {
        CameraPositionX += mouseDelta * (CameraTimeSpan / actualWidth);
    }

    /// <summary>
    /// Transforms the camera's field of view by some amount.
    /// </summary>
    /// <param name="amount"></param>
    public static void ChangeCameraFov(int amount)
    {
        CameraTimeSpan = (uint)Math.Clamp(CameraTimeSpan + amount, 100, GlobalTimeSpan);
    }
}