using SkiaSharp;
using Visubits.Core;

namespace Visubits.WPFApp.Components;

public static class SKImageInfoExtensions
{
    /// <summary>
    /// Gets an <see cref="SKMatrix"/> that describes the transformation
    /// from timeline positioned coordinates to screen positioned coordinates.
    /// </summary>
    /// <param name="info"></param>
    /// <param name="matrix"></param>
    public static void GetTimelineToScreenMatrix(this SKImageInfo info, ref SKMatrix matrix)
    {
        var scale = info.Width / (float)Timeline.CameraTimeSpan;
        var offset = (float)((-Timeline.CameraPositionX + (Timeline.CameraTimeSpan >> 1)) * scale);

        var scaleMatrix = SKMatrix.CreateScale(scale, 1);
        var translateMatrix = SKMatrix.CreateTranslation(offset, 0);

        SKMatrix.Concat(ref matrix,  translateMatrix, scaleMatrix);
    }
}