using System.Globalization;
using System.IO;
using System.Text.Json;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Shapes;

namespace TrainerApp;

// Interactive world map view (Wand/WeMod-style): works offline from embedded relief maps + Lang/Maps/<Game>.json,
// and switches to live player tracking, collectible status, NPC pins and 1-click teleport once connected in-game.
sealed class MapPanel : Border
{
    public static bool Supports(string gameName) =>
        typeof(MapPanel).Assembly.GetManifestResourceInfo($"TrainerApp.Maps.{gameName}.json") != null;

    sealed record WorldDef(int Index, string Slug, string Name, int W, int H);
    sealed record PinItem(long Id, int Layer, uint Color, double U, double V, string Name, string Sub);

    static readonly Color[] LayerColors =
    {
        Color.FromRgb(0x60, 0xA5, 0xFA), // 0 Places
        Color.FromRgb(0xF5, 0x9E, 0x0B), // 1 Missing collectibles
        Color.FromRgb(0x34, 0xD3, 0x99), // 2 Found collectibles
        Color.FromRgb(0xA7, 0x8B, 0xFA), // 3 Unique NPCs
        Color.FromRgb(0xEF, 0x23, 0x3C), // 4 Saved positions
        Color.FromRgb(0xF8, 0x71, 0x71), // 5 Nearby actors
    };

    readonly Action<int> requestMap;
    readonly Action<int, string> requestTeleport;
    readonly ComboBox worldBox;
    readonly TextBox searchBox;
    readonly Button centerBtn;
    readonly Border[] layerChips = new Border[6];
    readonly TextBlock[] layerLabels = new TextBlock[6];
    readonly bool[] layerOn = { true, true, false, false, true, false };
    readonly int[] layerCounts = new int[6];
    readonly MapCanvas canvas;
    readonly Border tooltipCard;
    readonly TextBlock tipTitle, tipSub, tipHint, statusLine, zoomLine;

    string currentGame = "";
    WorldDef[] worlds = Array.Empty<WorldDef>();
    PinItem[][] offlinePins = Array.Empty<PinItem[]>();
    PinItem[] activePins = Array.Empty<PinItem>();
    PinItem[] visiblePins = Array.Empty<PinItem>();
    int currentWorld;
    bool followPlayerWorld = true;
    bool updatingCombo;
    bool isLive;
    int playerWorld = -1;
    double playerU = -1, playerV = -1, playerYaw;

    public int RequestedWorld => followPlayerWorld ? -1 : currentWorld;

    public MapPanel(Action<int> requestMap, Action<int, string> requestTeleport)
    {
        this.requestMap = requestMap;
        this.requestTeleport = requestTeleport;
        Margin = new Thickness(16, 12, 16, 16);
        canvas = new MapCanvas(this);

        var root = new DockPanel();

        // Top bar: world selector, search box, Center on player, Reset view
        var topBar = new DockPanel { Margin = new Thickness(0, 0, 0, 10) };
        DockPanel.SetDock(topBar, Dock.Top);

        worldBox = new ComboBox { Width = 160, Margin = new Thickness(0, 0, 8, 0), VerticalAlignment = VerticalAlignment.Center };
        worldBox.SelectionChanged += (_, _) =>
        {
            if (updatingCombo || worldBox.SelectedIndex < 0 || worldBox.SelectedIndex >= worlds.Length) return;
            followPlayerWorld = false;
            SelectWorld(worldBox.SelectedIndex, resetView: true);
            if (isLive) this.requestMap(currentWorld);
        };
        DockPanel.SetDock(worldBox, Dock.Left);
        topBar.Children.Add(worldBox);

        var rightBtns = new StackPanel { Orientation = Orientation.Horizontal };
        DockPanel.SetDock(rightBtns, Dock.Right);
        centerBtn = new Button { Content = L.T("Center on player"), Margin = new Thickness(8, 0, 0, 0), IsEnabled = false };
        centerBtn.Click += (_, _) => CenterOnPlayer();
        var resetBtn = new Button { Content = L.T("Reset view"), Margin = new Thickness(8, 0, 0, 0) };
        resetBtn.Click += (_, _) => canvas.FitView();
        rightBtns.Children.Add(centerBtn);
        rightBtns.Children.Add(resetBtn);
        topBar.Children.Add(rightBtns);

        searchBox = new TextBox { Tag = L.T("Search map") };
        searchBox.TextChanged += (_, _) => RebuildVisiblePins();
        searchBox.PreviewKeyDown += (_, e) =>
        {
            if (e.Key == Key.Escape) { searchBox.Clear(); e.Handled = true; }
            else if (e.Key == Key.Enter && visiblePins.Length > 0)
            {
                canvas.FocusNormalized(visiblePins[0].U, visiblePins[0].V, 3.6);
                e.Handled = true;
            }
        };
        topBar.Children.Add(searchBox);
        root.Children.Add(topBar);

        // Layer chips row
        var chipWrap = new WrapPanel { Margin = new Thickness(0, 0, 0, 10) };
        DockPanel.SetDock(chipWrap, Dock.Top);
        string[] baseNames =
        {
            L.T("Places"),
            L.T("Missing collectibles"),
            L.T("Found collectibles"),
            L.T("Unique NPCs"),
            L.T("Saved positions"),
            L.T("Nearby actors"),
        };
        for (int i = 0; i < 6; i++)
        {
            int idx = i;
            var dot = new Ellipse
            {
                Width = 8, Height = 8,
                Fill = new SolidColorBrush(LayerColors[i]),
                VerticalAlignment = VerticalAlignment.Center,
                Margin = new Thickness(0, 0, 7, 0),
            };
            var lbl = new TextBlock { FontSize = 11.5, FontWeight = FontWeights.Medium, VerticalAlignment = VerticalAlignment.Center };
            layerLabels[i] = lbl;
            var row = new StackPanel { Orientation = Orientation.Horizontal };
            row.Children.Add(dot);
            row.Children.Add(lbl);
            var chip = new Border
            {
                CornerRadius = new CornerRadius(13),
                BorderThickness = new Thickness(1),
                Padding = new Thickness(10, 4, 11, 4),
                Margin = new Thickness(0, 0, 6, 6),
                Cursor = Cursors.Hand,
                Child = row,
                Tag = baseNames[i],
            };
            chip.MouseLeftButtonUp += (_, _) =>
            {
                layerOn[idx] = !layerOn[idx];
                StyleChip(idx);
                RebuildVisiblePins();
            };
            layerChips[i] = chip;
            StyleChip(i);
            chipWrap.Children.Add(chip);
        }
        root.Children.Add(chipWrap);

        // Viewport card
        var viewportGrid = new Grid { ClipToBounds = true, Background = new SolidColorBrush(Color.FromRgb(0x0B, 0x11, 0x18)) };
        viewportGrid.Children.Add(canvas);

        // Floating hover tooltip
        var tipStack = new StackPanel { MaxWidth = 280 };
        tipTitle = new TextBlock { FontWeight = FontWeights.SemiBold, FontSize = 12.5, Foreground = Res("Fg"), TextWrapping = TextWrapping.Wrap };
        tipSub = new TextBlock { FontSize = 11, Foreground = Res("Soft"), Margin = new Thickness(0, 2, 0, 0), TextWrapping = TextWrapping.Wrap };
        tipHint = new TextBlock { FontSize = 10.5, Foreground = Res("ActionFg"), Margin = new Thickness(0, 4, 0, 0) };
        tipStack.Children.Add(tipTitle);
        tipStack.Children.Add(tipSub);
        tipStack.Children.Add(tipHint);
        tooltipCard = new Border
        {
            Background = new SolidColorBrush(Color.FromArgb(0xF0, 0x0A, 0x0A, 0x0E)),
            BorderBrush = Res("Line"),
            BorderThickness = new Thickness(1),
            CornerRadius = new CornerRadius(10),
            Padding = new Thickness(11, 7, 12, 8),
            HorizontalAlignment = HorizontalAlignment.Left,
            VerticalAlignment = VerticalAlignment.Top,
            IsHitTestVisible = false,
            Visibility = Visibility.Collapsed,
            Child = tipStack,
        };
        viewportGrid.Children.Add(tooltipCard);

        // Bottom overlay bar (status + zoom)
        var bottomOverlay = new Border
        {
            Background = new SolidColorBrush(Color.FromArgb(0xCC, 0x07, 0x07, 0x0A)),
            BorderBrush = Res("GlassLine"),
            BorderThickness = new Thickness(0, 1, 0, 0),
            Padding = new Thickness(14, 6, 14, 6),
            VerticalAlignment = VerticalAlignment.Bottom,
            IsHitTestVisible = false,
        };
        var bottomDock = new DockPanel();
        zoomLine = new TextBlock { FontSize = 11, Foreground = Res("Dim"), FontFamily = (FontFamily)Application.Current.FindResource("Mono") };
        DockPanel.SetDock(zoomLine, Dock.Right);
        statusLine = new TextBlock { FontSize = 11.5, Foreground = Res("Soft"), TextTrimming = TextTrimming.CharacterEllipsis };
        bottomDock.Children.Add(zoomLine);
        bottomDock.Children.Add(statusLine);
        bottomOverlay.Child = bottomDock;
        viewportGrid.Children.Add(bottomOverlay);

        var frame = new Border
        {
            CornerRadius = new CornerRadius(16),
            BorderBrush = Res("CardLine"),
            BorderThickness = new Thickness(1),
            ClipToBounds = true,
            Child = viewportGrid,
        };
        root.Children.Add(frame);
        Child = root;
        UpdateStatusText();
    }

    static Brush Res(string key) => (Brush)Application.Current.FindResource(key);

    void StyleChip(int idx)
    {
        bool on = layerOn[idx];
        var chip = layerChips[idx];
        var baseName = (string)chip.Tag;
        layerLabels[idx].Text = $"{baseName} ({layerCounts[idx]})";
        layerLabels[idx].Foreground = Res(on ? "Fg" : "Dim");
        chip.Background = on ? new SolidColorBrush(Color.FromArgb(0x28, LayerColors[idx].R, LayerColors[idx].G, LayerColors[idx].B)) : Res("Control");
        chip.BorderBrush = on ? new SolidColorBrush(Color.FromArgb(0x88, LayerColors[idx].R, LayerColors[idx].G, LayerColors[idx].B)) : Res("Line");
        chip.Opacity = on ? 1.0 : 0.72;
    }

    public void LoadGame(string gameName)
    {
        if (currentGame == gameName && worlds.Length > 0) return;
        currentGame = gameName;
        worlds = Array.Empty<WorldDef>();
        offlinePins = Array.Empty<PinItem[]>();
        isLive = false;
        playerWorld = -1;
        followPlayerWorld = true;

        using var s = typeof(MapPanel).Assembly.GetManifestResourceStream($"TrainerApp.Maps.{gameName}.json");
        if (s == null) return;
        using var doc = JsonDocument.Parse(s);
        var wList = new List<WorldDef>();
        foreach (var w in doc.RootElement.GetProperty("worlds").EnumerateArray())
            wList.Add(new WorldDef(
                w.GetProperty("index").GetInt32(),
                w.GetProperty("slug").GetString() ?? "tamriel",
                w.GetProperty("name").GetString() ?? "World",
                w.GetProperty("w").GetInt32(),
                w.GetProperty("h").GetInt32()));
        worlds = wList.ToArray();

        var pByWorld = new List<PinItem[]>();
        foreach (var arr in doc.RootElement.GetProperty("pins").EnumerateArray())
            pByWorld.Add(ParsePinsArray(arr));
        offlinePins = pByWorld.ToArray();

        updatingCombo = true;
        worldBox.ItemsSource = worlds.Select(w => w.Name).ToArray();
        worldBox.SelectedIndex = 0;
        updatingCombo = false;
        SelectWorld(0, resetView: true);
    }

    public void SetOffline()
    {
        if (!isLive && activePins.Length > 0) return;
        isLive = false;
        playerWorld = -1;
        followPlayerWorld = true;
        centerBtn.IsEnabled = false;
        ApplyOfflineWorldPins();
        UpdateStatusText();
    }

    public void ApplyLiveMessage(string? jsonText)
    {
        if (string.IsNullOrEmpty(jsonText) || worlds.Length == 0) return;
        try
        {
            using var doc = JsonDocument.Parse(jsonText);
            var root = doc.RootElement;
            if (!root.TryGetProperty("live", out var liveProp) || !liveProp.GetBoolean())
            {
                SetOffline();
                return;
            }
            bool becameLive = !isLive;
            isLive = true;
            int w = root.GetProperty("world").GetInt32();
            if (root.TryGetProperty("player", out var pl))
            {
                playerWorld = pl.GetProperty("world").GetInt32();
                playerU = pl.GetProperty("u").GetDouble();
                playerV = pl.GetProperty("v").GetDouble();
                playerYaw = pl.GetProperty("yaw").GetDouble();
            }
            centerBtn.IsEnabled = playerWorld >= 0 && playerWorld < worlds.Length;

            if (w >= 0 && w < worlds.Length && w != currentWorld)
            {
                updatingCombo = true;
                worldBox.SelectedIndex = w;
                updatingCombo = false;
                SelectWorld(w, resetView: true, loadOfflinePins: false);
            }

            if (root.TryGetProperty("counts", out var cntArr))
            {
                int i = 0;
                foreach (var c in cntArr.EnumerateArray())
                    if (i < 6) layerCounts[i++] = c.GetInt32();
            }
            activePins = root.TryGetProperty("pins", out var pinsEl) ? ParsePinsArray(pinsEl) : Array.Empty<PinItem>();
            for (int i = 0; i < 6; i++) StyleChip(i);
            RebuildVisiblePins();
            UpdateStatusText();
            if (becameLive && playerWorld == currentWorld && playerU is >= 0 and <= 1 && playerV is >= 0 and <= 1)
                canvas.FocusNormalized(playerU, playerV, 2.4);
        }
        catch (JsonException) { }
    }

    static PinItem[] ParsePinsArray(JsonElement arr)
    {
        var list = new List<PinItem>(arr.GetArrayLength());
        foreach (var p in arr.EnumerateArray())
        {
            if (p.ValueKind != JsonValueKind.Array || p.GetArrayLength() < 7) continue;
            list.Add(new PinItem(
                p[0].GetInt64(),
                p[1].GetInt32(),
                p[2].GetUInt32(),
                p[3].GetDouble(),
                p[4].GetDouble(),
                p[5].GetString() ?? "",
                p[6].GetString() ?? ""));
        }
        return list.ToArray();
    }

    void SelectWorld(int idx, bool resetView, bool loadOfflinePins = true)
    {
        if (idx < 0 || idx >= worlds.Length) return;
        currentWorld = idx;
        var w = worlds[idx];
        BitmapImage? bmp = null;
        try
        {
            var uri = new Uri($"pack://application:,,,/Images/Maps/{Uri.EscapeDataString(currentGame)}/{w.Slug}.jpg", UriKind.Absolute);
            bmp = new BitmapImage();
            bmp.BeginInit();
            bmp.UriSource = uri;
            bmp.CacheOption = BitmapCacheOption.OnLoad;
            bmp.EndInit();
            bmp.Freeze();
        }
        catch (IOException) { bmp = null; }
        canvas.SetBitmap(bmp, w.W, w.H, resetView);
        if (!isLive && loadOfflinePins) ApplyOfflineWorldPins();
        else if (isLive && !loadOfflinePins)
        {
            activePins = Array.Empty<PinItem>();
            visiblePins = Array.Empty<PinItem>();
            canvas.ClearHover();
            canvas.InvalidateVisual();
        }
    }

    void ApplyOfflineWorldPins()
    {
        activePins = currentWorld >= 0 && currentWorld < offlinePins.Length ? offlinePins[currentWorld] : Array.Empty<PinItem>();
        Array.Clear(layerCounts);
        foreach (var p in activePins)
            if (p.Layer is >= 0 and < 6) layerCounts[p.Layer]++;
        for (int i = 0; i < 6; i++) StyleChip(i);
        RebuildVisiblePins();
    }

    void RebuildVisiblePins()
    {
        var q = searchBox.Text.Trim();
        var list = new List<PinItem>(activePins.Length);
        foreach (var p in activePins)
        {
            if (p.Layer is < 0 or >= 6 || (q.Length == 0 && !layerOn[p.Layer])) continue;
            if (q.Length > 0
                && !p.Name.Contains(q, StringComparison.OrdinalIgnoreCase)
                && !p.Sub.Contains(q, StringComparison.OrdinalIgnoreCase))
                continue;
            list.Add(p);
        }
        visiblePins = list.ToArray();
        canvas.ClearHover();
        canvas.InvalidateVisual();
    }

    void CenterOnPlayer()
    {
        if (!isLive || playerWorld < 0 || playerWorld >= worlds.Length) return;
        followPlayerWorld = true;
        if (playerWorld != currentWorld)
        {
            updatingCombo = true;
            worldBox.SelectedIndex = playerWorld;
            updatingCombo = false;
            SelectWorld(playerWorld, resetView: true, loadOfflinePins: false);
            requestMap(playerWorld);
        }
        if (playerU is >= 0 and <= 1 && playerV is >= 0 and <= 1)
            canvas.FocusNormalized(playerU, playerV, 3.2);
    }

    void UpdateStatusText()
    {
        statusLine.Text = isLive
            ? L.T("Live map: click any pin or right-click terrain to teleport. Drag to pan, wheel to zoom.")
            : L.T("Offline map preview: connect in-game for live player tracking and one-click teleport.");
    }

    void ShowHover(PinItem? pin, Point screenPt)
    {
        if (pin == null)
        {
            tooltipCard.Visibility = Visibility.Collapsed;
            return;
        }
        tipTitle.Text = pin.Name;
        tipSub.Text = pin.Sub;
        tipSub.Visibility = pin.Sub.Length > 0 ? Visibility.Visible : Visibility.Collapsed;
        tipHint.Text = isLive ? L.T("Click to teleport") : L.T("Connect in-game to teleport");
        tooltipCard.Visibility = Visibility.Visible;
        tooltipCard.Measure(new Size(300, 200));
        var sz = tooltipCard.DesiredSize;
        double x = screenPt.X + 14;
        double y = screenPt.Y - sz.Height - 10;
        if (x + sz.Width > canvas.ActualWidth - 8) x = Math.Max(8, screenPt.X - sz.Width - 14);
        if (y < 8) y = Math.Min(Math.Max(8, canvas.ActualHeight - sz.Height - 36), screenPt.Y + 16);
        tooltipCard.Margin = new Thickness(x, y, 0, 0);
    }

    void OnZoomChanged(double relativeZoom) =>
        zoomLine.Text = string.Create(CultureInfo.InvariantCulture, $"{Math.Round(relativeZoom * 100):0}%");

    void OnPinClicked(PinItem pin)
    {
        if (!isLive) return;
        requestTeleport(currentWorld, $"pin:{pin.Id}");
    }

    void OnTerrainClicked(double u, double v)
    {
        if (!isLive || u is < 0 or > 1 || v is < 0 or > 1) return;
        requestTeleport(currentWorld, string.Create(CultureInfo.InvariantCulture, $"uv:{u:F5},{v:F5}"));
    }

    // Hardware-rendered map + pins + directional player arrow (handles 1,000+ pins at 60 fps).
    sealed class MapCanvas : FrameworkElement
    {
        static readonly Brush[] LayerBrushes = LayerColors.Select(c =>
        {
            var b = new SolidColorBrush(c);
            b.Freeze();
            return (Brush)b;
        }).ToArray();
        static readonly Pen PinOutline = FrozenPen(Color.FromArgb(0xE0, 0x05, 0x05, 0x08), 1.5);
        static readonly Pen HoverHalo = FrozenPen(Colors.White, 2.2);
        static readonly Pen MapBorder = FrozenPen(Color.FromArgb(0x30, 0xFF, 0xFF, 0xFF), 1.0);
        static readonly Brush PlayerFill = FrozenBrush(Color.FromRgb(0xFB, 0xBF, 0x24));
        static readonly Pen PlayerPen = FrozenPen(Colors.White, 1.8);
        static readonly Brush PlayerHalo = FrozenBrush(Color.FromArgb(0x44, 0xEF, 0x23, 0x3C));

        static SolidColorBrush FrozenBrush(Color c) { var b = new SolidColorBrush(c); b.Freeze(); return b; }
        static Pen FrozenPen(Color c, double t) { var p = new Pen(FrozenBrush(c), t); p.Freeze(); return p; }

        readonly MapPanel owner;
        BitmapSource? bitmap;
        double mapW = 1024, mapH = 752;
        double scale = 1.0, fitScale = 1.0;
        double panX, panY;
        bool needsFit = true;
        bool dragging, movedDuringDrag;
        Point dragStart, panStart;
        PinItem? hovered;

        public MapCanvas(MapPanel owner)
        {
            this.owner = owner;
            ClipToBounds = true;
            Cursor = Cursors.Hand;
            RenderOptions.SetBitmapScalingMode(this, BitmapScalingMode.HighQuality);
            SizeChanged += (_, _) =>
            {
                UpdateFitScale();
                if (needsFit) FitView();
                else ClampPan();
            };
        }

        public void SetBitmap(BitmapSource? bmp, int w, int h, bool reset)
        {
            bitmap = bmp;
            mapW = Math.Max(64, w);
            mapH = Math.Max(64, h);
            UpdateFitScale();
            if (reset) FitView();
            else { ClampPan(); InvalidateVisual(); }
        }

        void UpdateFitScale()
        {
            if (ActualWidth < 16 || ActualHeight < 16) return;
            fitScale = Math.Min((ActualWidth - 20) / mapW, (ActualHeight - 44) / mapH);
            if (fitScale <= 0) fitScale = 0.25;
        }

        public void FitView()
        {
            UpdateFitScale();
            if (ActualWidth < 16 || ActualHeight < 16) { needsFit = true; return; }
            needsFit = false;
            scale = fitScale;
            panX = (ActualWidth - mapW * scale) * 0.5;
            panY = (ActualHeight - 28 - mapH * scale) * 0.5;
            owner.OnZoomChanged(1.0);
            ClearHover();
            InvalidateVisual();
        }

        public void FocusNormalized(double u, double v, double relZoom)
        {
            UpdateFitScale();
            if (ActualWidth < 16 || ActualHeight < 16) return;
            needsFit = false;
            scale = Math.Clamp(fitScale * relZoom, fitScale * 0.85, fitScale * 14.0);
            panX = ActualWidth * 0.5 - u * mapW * scale;
            panY = (ActualHeight - 28) * 0.5 - v * mapH * scale;
            ClampPan();
            owner.OnZoomChanged(scale / fitScale);
            InvalidateVisual();
        }

        void ClampPan()
        {
            if (ActualWidth < 16 || ActualHeight < 16) return;
            double w = mapW * scale, h = mapH * scale;
            double padX = Math.Max(48, ActualWidth * 0.25);
            double padY = Math.Max(48, ActualHeight * 0.25);
            panX = Math.Clamp(panX, ActualWidth - w - padX, padX);
            panY = Math.Clamp(panY, ActualHeight - h - padY, padY);
        }

        public void ClearHover()
        {
            hovered = null;
            owner.ShowHover(null, default);
        }

        protected override void OnMouseWheel(MouseWheelEventArgs e)
        {
            if (ActualWidth < 16 || ActualHeight < 16) return;
            var pos = e.GetPosition(this);
            double factor = e.Delta > 0 ? 1.22 : 1.0 / 1.22;
            double next = Math.Clamp(scale * factor, fitScale * 0.85, fitScale * 14.0);
            if (Math.Abs(next - scale) > 1e-6)
            {
                panX = pos.X - (pos.X - panX) * (next / scale);
                panY = pos.Y - (pos.Y - panY) * (next / scale);
                scale = next;
                needsFit = false;
                ClampPan();
                owner.OnZoomChanged(scale / fitScale);
                UpdateHover(pos);
                InvalidateVisual();
            }
            e.Handled = true;
        }

        protected override void OnMouseLeftButtonDown(MouseButtonEventArgs e)
        {
            var pos = e.GetPosition(this);
            if (e.ClickCount == 2 && hovered == null)
            {
                double u = (pos.X - panX) / (mapW * scale);
                double v = (pos.Y - panY) / (mapH * scale);
                owner.OnTerrainClicked(u, v);
                e.Handled = true;
                return;
            }
            dragging = true;
            movedDuringDrag = false;
            dragStart = pos;
            panStart = new Point(panX, panY);
            CaptureMouse();
            e.Handled = true;
        }

        protected override void OnMouseMove(MouseEventArgs e)
        {
            var pos = e.GetPosition(this);
            if (dragging)
            {
                double dx = pos.X - dragStart.X, dy = pos.Y - dragStart.Y;
                if (!movedDuringDrag && (Math.Abs(dx) > 4 || Math.Abs(dy) > 4))
                {
                    movedDuringDrag = true;
                    Cursor = Cursors.SizeAll;
                    ClearHover();
                }
                if (movedDuringDrag)
                {
                    panX = panStart.X + dx;
                    panY = panStart.Y + dy;
                    ClampPan();
                    InvalidateVisual();
                }
                return;
            }
            UpdateHover(pos);
        }

        protected override void OnMouseLeftButtonUp(MouseButtonEventArgs e)
        {
            var pos = e.GetPosition(this);
            bool wasClick = dragging && !movedDuringDrag;
            dragging = false;
            movedDuringDrag = false;
            Cursor = Cursors.Hand;
            ReleaseMouseCapture();
            if (wasClick)
            {
                UpdateHover(pos);
                if (hovered != null) owner.OnPinClicked(hovered);
            }
            e.Handled = true;
        }

        protected override void OnMouseRightButtonUp(MouseButtonEventArgs e)
        {
            var pos = e.GetPosition(this);
            double u = (pos.X - panX) / (mapW * scale);
            double v = (pos.Y - panY) / (mapH * scale);
            owner.OnTerrainClicked(u, v);
            e.Handled = true;
        }

        protected override void OnMouseLeave(MouseEventArgs e)
        {
            if (!dragging) ClearHover();
            InvalidateVisual();
        }

        void UpdateHover(Point pos)
        {
            PinItem? best = null;
            double bestDistSq = 11.0 * 11.0;
            var pins = owner.visiblePins;
            for (int i = pins.Length - 1; i >= 0; i--)
            {
                var p = pins[i];
                double sx = panX + p.U * mapW * scale;
                double sy = panY + p.V * mapH * scale;
                double d2 = (pos.X - sx) * (pos.X - sx) + (pos.Y - sy) * (pos.Y - sy);
                if (d2 <= bestDistSq)
                {
                    bestDistSq = d2;
                    best = p;
                }
            }
            if (!ReferenceEquals(best, hovered))
            {
                hovered = best;
                InvalidateVisual();
            }
            if (hovered != null)
            {
                var pt = new Point(panX + hovered.U * mapW * scale, panY + hovered.V * mapH * scale);
                owner.ShowHover(hovered, pt);
            }
            else owner.ShowHover(null, default);
        }

        protected override void OnRender(DrawingContext dc)
        {
            dc.DrawRectangle(Brushes.Transparent, null, new Rect(0, 0, ActualWidth, ActualHeight));
            var mapRect = new Rect(panX, panY, mapW * scale, mapH * scale);
            if (bitmap != null) dc.DrawImage(bitmap, mapRect);
            else dc.DrawRectangle(FrozenBrush(Color.FromRgb(0x11, 0x18, 0x22)), null, mapRect);
            dc.DrawRectangle(null, MapBorder, mapRect);

            var pins = owner.visiblePins;
            for (int i = 0; i < pins.Length; i++)
            {
                var p = pins[i];
                if (ReferenceEquals(p, hovered)) continue;
                double sx = panX + p.U * mapW * scale;
                double sy = panY + p.V * mapH * scale;
                if (sx < -12 || sy < -12 || sx > ActualWidth + 12 || sy > ActualHeight + 12) continue;
                var brush = p.Layer is >= 0 and < 6 ? LayerBrushes[p.Layer] : LayerBrushes[0];
                double r = p.Layer == 0 ? 4.4 : 5.6;
                dc.DrawEllipse(brush, PinOutline, new Point(sx, sy), r, r);
            }

            if (hovered != null)
            {
                double sx = panX + hovered.U * mapW * scale;
                double sy = panY + hovered.V * mapH * scale;
                var brush = hovered.Layer is >= 0 and < 6 ? LayerBrushes[hovered.Layer] : LayerBrushes[0];
                dc.DrawEllipse(null, HoverHalo, new Point(sx, sy), 9.5, 9.5);
                dc.DrawEllipse(brush, PinOutline, new Point(sx, sy), 6.8, 6.8);
            }

            if (owner.isLive && owner.playerWorld == owner.currentWorld
                && owner.playerU is >= 0 and <= 1 && owner.playerV is >= 0 and <= 1)
            {
                double px = panX + owner.playerU * mapW * scale;
                double py = panY + owner.playerV * mapH * scale;
                dc.DrawEllipse(PlayerHalo, null, new Point(px, py), 14, 14);
                double deg = owner.playerYaw * (180.0 / Math.PI);
                dc.PushTransform(new RotateTransform(deg, px, py));
                var arrow = new StreamGeometry();
                using (var g = arrow.Open())
                {
                    g.BeginFigure(new Point(px, py - 10.5), isFilled: true, isClosed: true);
                    g.LineTo(new Point(px + 7.2, py + 7.5), isStroked: true, isSmoothJoin: true);
                    g.LineTo(new Point(px, py + 3.5), isStroked: true, isSmoothJoin: true);
                    g.LineTo(new Point(px - 7.2, py + 7.5), isStroked: true, isSmoothJoin: true);
                }
                arrow.Freeze();
                dc.DrawGeometry(PlayerFill, PlayerPen, arrow);
                dc.Pop();
            }
        }
    }
}
