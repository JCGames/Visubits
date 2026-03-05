using System.Collections.Immutable;
using System.Timers;
using System.Windows.Input;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging;
using SkiaSharp;
using SkiaSharp.Views.Desktop;
using SkiaSharp.Views.WPF;
using Visubits.Core;
using Visubits.Service;
using Timer = System.Timers.Timer;

namespace Visubits.WPFApp.Components;

/// <summary>
/// Describes the timeline viewport.
/// </summary>
public class TimelineViewport : SKElement
{
    private readonly ILogger<TimelineViewport> _logger;
    private readonly VisubitsService _service;
    private readonly Timer _updateTimer;
    private readonly Config _config;
    private ImmutableList<Sample> _samples = [];
    private Task? _calculateNumberTask;
    
    private float _surfaceWidth;
    private float _surfaceHeight;

    private bool _isMouseHovered;
    private ushort _currentHoveredNumber;
    private SKPoint _mousePosition;

    private readonly List<Channel> _channels = [];

    private bool _renderingCurrentFrame;
    
    public TimelineViewport()
    {
        _logger = (ILogger<TimelineViewport>)App.ServiceProvider.GetRequiredService(typeof(ILogger<TimelineViewport>));
        _service = App.ServiceProvider.GetRequiredService<VisubitsService>();
        _config = App.ServiceProvider.GetRequiredService<Config>();
        
        _updateTimer = new Timer(10);
        _updateTimer.Elapsed += OnUpdateTimerElapsed;
        _updateTimer.Start();
    }
    
    protected override void OnInitialized(EventArgs e)
    {
        Height = 1600;

        // set up the 16 channels for this SKElement's canvas
        for (var i = 0; i < 16; i++)
        {
            var paint = new SKPaint();
            var random = new Random(DateTime.Now.Microsecond);
            
            paint.Style = SKPaintStyle.Fill;
            paint.Color = new SKColor((byte)random.Next(0, 256), (byte)random.Next(0, 256), (byte)random.Next(0, 256), 50);
            
            _channels.Add(new Channel(paint)
            {
                Height = 100, 
                BitIndex = i
            });
        }
        
        Timeline.CenterCamera();
    }

    protected override void OnPaintSurface(SKPaintSurfaceEventArgs e)
    {
        _renderingCurrentFrame = true;
        
        var canvas = e.Surface.Canvas;
        _surfaceWidth = e.Info.Width;
        _surfaceHeight = e.Info.Height;

        var matrix = new SKMatrix();
        e.Info.GetTimelineToScreenMatrix(ref matrix);

        canvas.Clear(SKColors.WhiteSmoke);

        var totalHeight = 0f;

        /*
         * Draw each channel.
         */
        using (var paint = new SKPaint())
        {
            paint.Color = SKColors.DimGray;
            paint.PathEffect = SKPathEffect.CreateDash([2, 4, 3, 4], 0);
            paint.StrokeWidth = 3;
            
            foreach (var channel in _channels)
            {
                canvas.DrawRect(0, totalHeight, _surfaceWidth, channel.Height, channel.Paint);
                totalHeight += channel.Height;
                canvas.DrawLine(0, totalHeight, _surfaceWidth, totalHeight, paint);
            }
        }
        
        // draw points
        totalHeight = 0f;

        /*
         * Draws all the lines for each channels samples.
         *
         * Works by keeping a memory of the last point drawn
         * and drawing the next based on that previous line.
         */
        if (_samples.Count > 0)
        {
            using var paint = new SKPaint();
            paint.Color = SKColors.Black;
            paint.StrokeWidth = 3;

            foreach (var channel in _channels)
            {
                var prevX = _samples[0].Timestamp;
                var prevIsHigh = ((_samples[0].Bits >> (15 - channel.BitIndex)) & 1) > 0;
                
                for (var i = 0; i < _samples.Count; i++)
                {
                    var isHigh = ((_samples[i].Bits >> (15 - channel.BitIndex)) & 1) > 0;
                    
                    // only render lines on a change
                    if (i != _samples.Count - 1 && prevIsHigh == isHigh) continue;

                    var prevHeight = prevIsHigh ? totalHeight + 10 : totalHeight + channel.Height - 10;
                    var currentHeight = isHigh ? totalHeight + 10 : totalHeight + channel.Height - 10;

                    paint.Color = prevIsHigh ? SKColors.Red : SKColors.Blue;
                    
                    var point1 = matrix.MapPoint(new SKPoint(prevX, prevHeight));
                    var point2 = matrix.MapPoint(new SKPoint(_samples[i].Timestamp, prevHeight));
                    canvas.DrawLine(point1, point2, paint);

                    paint.Color = SKColors.Black;
                    
                    if (prevIsHigh != isHigh)
                    {
                        var point3 = matrix.MapPoint(new SKPoint(_samples[i].Timestamp, prevHeight));
                        var point4 = matrix.MapPoint(new SKPoint(_samples[i].Timestamp, currentHeight));
                        canvas.DrawLine(point3, point4, paint);
                    }
                    
                    prevX = _samples[i].Timestamp;
                    prevIsHigh = isHigh;
                }
                
                totalHeight += channel.Height;
            }
        }
        
        totalHeight = 0f;
        
        /*
         * Draw the names of each channel.
         */
        using (var paint = new SKPaint())
        {
            foreach (var channel in _channels)
            {
                paint.Color = SKColors.White;
                canvas.DrawRect(0, totalHeight, 120, 20, paint);
                
                paint.Color = SKColors.Black;
                canvas.DrawText($"Channel Bit Index: {channel.BitIndex}", 5, totalHeight + 15, SKTextAlign.Left, new SKFont(SKTypeface.Default), paint);
                totalHeight += channel.Height;
            }
        }
        
        /*
         * Displays a line that also shows a number that is the
         * number of the currently hovered over sample.
         */
        if (_config.ShowSpliceLine && _isMouseHovered)
        {
            using var paint = new SKPaint();
            paint.Color = SKColors.White;
            canvas.DrawRect(_mousePosition.X, _mousePosition.Y - 20, 80, 30, paint);
            
            paint.Color = SKColors.Black;
            paint.StrokeWidth = 2;
            canvas.DrawLine(_mousePosition.X, 0, _mousePosition.X, _surfaceHeight, paint);
            
            paint.Color = SKColors.Black;
            paint.StrokeWidth = 4;
            canvas.DrawText($"{_currentHoveredNumber}", _mousePosition.X + 5, _mousePosition.Y, SKTextAlign.Left, new SKFont(SKTypeface.Default, 20), paint);
        }

        _renderingCurrentFrame = false;
    }

    protected override void OnMouseEnter(MouseEventArgs e) => _isMouseHovered = true;

    protected override void OnMouseLeave(MouseEventArgs e) => _isMouseHovered = false;

    protected override void OnMouseMove(MouseEventArgs e)
    {
        _mousePosition = GetMousePosition();
        var x = Timeline.FromScreenToTimeline(_mousePosition.X, _surfaceWidth);
        
        // only run this calculation when the previous calculation finished
        if (_config.ShowSpliceLine && (_calculateNumberTask is null || _calculateNumberTask.IsCompleted))
        {
            _calculateNumberTask = Task.Run(() =>
            {
                var min = ulong.MaxValue;
        
                foreach (var sample in _samples)
                {
                    if (x < sample.Timestamp && sample.Timestamp - x < min)
                    {
                        _currentHoveredNumber = Mirror(sample.Bits);
                        min = sample.Timestamp - x;
                    }
                    else if (x - sample.Timestamp < min)
                    {
                        _currentHoveredNumber = Mirror(sample.Bits);
                        min = x - sample.Timestamp;
                    }
                }
            });
        }
    }

    protected override void OnMouseWheel(MouseWheelEventArgs e)
    {
        if ((Keyboard.Modifiers & ModifierKeys.Control) == 0) return;
        
        foreach (var channel in _channels)
        {
            channel.Height += e.Delta * 0.1f;
            channel.Height = Math.Clamp(channel.Height, 30, 120);
        }
        e.Handled = true;
    }

    /// <summary>
    /// Retrieves a snapshot from the <see cref="VisubitsService"/> and
    /// asks the <see cref="SKElement"/> to refresh/update itself.
    /// </summary>
    /// <param name="sender"></param>
    /// <param name="e"></param>
    private void OnUpdateTimerElapsed(object? sender, ElapsedEventArgs e)
    {
        if (_renderingCurrentFrame) return;
        
        _samples = _service.GetSamplesSnapshot();
        Dispatcher.Invoke(InvalidateVisual);
    }

    /// <summary>
    /// Mirrors a byte. High bits go to the low bit, low bits go to the high bit.
    /// </summary>
    /// <param name="value"></param>
    /// <returns></returns>
    private static ushort Mirror(ushort value) 
    {
        ushort result = 0;
        
        for (var i = 0; i < 16; i++)
        {
            result <<= 1;
            result |= (ushort)(value & 1);
            value >>= 1;
        }
        
        return result;
    }
    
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