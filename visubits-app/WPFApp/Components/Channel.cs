using SkiaSharp;

namespace Visubits.WPFApp.Components;

/// <summary>
/// Describes a channel on the timeline view.
/// </summary>
public class Channel(SKPaint paint)
{
    public float Height { get; set; }
    public int BitIndex { get; set; }
    public SKPaint Paint { get; set; } = paint;
}