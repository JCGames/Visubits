using System.Windows;
using System.Windows.Input;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging;
using SkiaSharp;
using SkiaSharp.Views.Desktop;
using SkiaSharp.Views.WPF;
using Visubits.Core;

namespace Visubits.WPFApp.Components;

public class TimelineBar : SKElement
{
    private readonly ILogger<TimelineBar> _logger;
    
    public static int NumberOfTicks { get; set; } = 20;

    private float _surfaceWidth;
    private float _surfaceHeight;
    
    private bool _isMouseDragging;
    private Point _lastMousePosition;
    private DateTime _lastLeftClickTimestamp;

    public TimelineBar()
    {
        _logger = (ILogger<TimelineBar>)App.ServiceProvider.GetRequiredService(typeof(ILogger<TimelineBar>));
        
        Focusable = true;

        Timeline.CameraRatioChanged += _ => Dispatcher.Invoke(InvalidateVisual);
        Timeline.CameraPositionChanged += _ => Dispatcher.Invoke(InvalidateVisual);
    }
    
    protected override void OnPaintSurface(SKPaintSurfaceEventArgs e)
    {
        var canvas = e.Surface.Canvas;
        _surfaceWidth = e.Info.Width;
        _surfaceHeight = e.Info.Height;
        
        var matrix = new SKMatrix();
        e.Info.GetTimelineToScreenMatrix(ref matrix);
        
        var distanceBetweenMajor = Timeline.GlobalTimeSpan / (float)NumberOfTicks;
        var distanceBetweenMinor = distanceBetweenMajor / 10f;

        canvas.Clear(SKColors.Black);
        
        using (var paint = new SKPaint())
        {
            paint.StrokeWidth = 1;
            
            for (var i = 0; i < NumberOfTicks + 1; i++)
            {
                paint.Color = SKColors.White;
                var point1 = matrix.MapPoint(new SKPoint(i * distanceBetweenMajor, 0));
                var point2 = matrix.MapPoint(new SKPoint(i * distanceBetweenMajor, e.Info.Height));
                canvas.DrawLine(point1, point2, paint);

                if (i == NumberOfTicks) continue;
                
                paint.Color = SKColors.LightGray;
                for (var j = 1; j < 10; ++j)
                {
                    var point3 = matrix.MapPoint(new SKPoint(i * distanceBetweenMajor + j * distanceBetweenMinor, e.Info.Height * 0.5f));
                    var point4 = matrix.MapPoint(new SKPoint(i * distanceBetweenMajor + j * distanceBetweenMinor, e.Info.Height));
                    canvas.DrawLine(point3, point4, paint);
                }
            }
        }
    }

    protected override void OnMouseLeftButtonDown(MouseButtonEventArgs e)
    {
        var currentLeftClickTimestamp = DateTime.Now;

        if (currentLeftClickTimestamp - _lastLeftClickTimestamp < TimeSpan.FromMilliseconds(200))
        {
            Timeline.CenterCamera();
            Timeline.CameraTimeSpan = Timeline.GlobalTimeSpan;
            InvalidateVisual();
            e.Handled = true;
        }
        else if (!_isMouseDragging)
        {
            Mouse.Capture(this);
            _lastMousePosition = Mouse.GetPosition(this);
            _isMouseDragging = true;
            e.Handled = true;
        }
        
        _lastLeftClickTimestamp = currentLeftClickTimestamp;
    }

    protected override void OnMouseMove(MouseEventArgs e)
    {
        if (!_isMouseDragging) return;
        
        var mousePosition = Mouse.GetPosition(this);
        var delta = _lastMousePosition - mousePosition;
             
        Timeline.MoveCameraByMouseDelta(delta.X, _surfaceWidth);
             
        _lastMousePosition = mousePosition;
        
        InvalidateVisual();
    }

    protected override void OnMouseLeftButtonUp(MouseButtonEventArgs e)
    {
        Mouse.Capture(null);
        _isMouseDragging = false;
    }
    
    protected override void OnMouseWheel(MouseWheelEventArgs e)
    {
        var delta = e.Delta;
        
        Timeline.ChangeCameraFov(-delta);
        
        InvalidateVisual();
    }

    protected override void OnMouseEnter(MouseEventArgs e) => Focus();

    /// <summary>
    /// Gets the mouse position relative to the <see cref="SKCanvas"/>.
    /// </summary>
    /// <returns></returns>
    private SKPoint GetMousePosition()
    {
        var point = Mouse.GetPosition(this);
        var scaleX = (float)(_surfaceWidth / ActualWidth);
        var scaleY = (float)(_surfaceHeight / ActualHeight);

        return new SKPoint((float)(point.X * scaleX), (float)(point.Y * scaleY));
    }
}