# libvlcjni 3 to 4 Migration Guide

This guide documents the API-breaking changes in libvlcjni 4 and helps
applications written against libvlcjni 3 port to it. It covers the removed,
renamed and reworked Java APIs, the new functionality, and the behavioral
differences to be aware of. A migration checklist is provided at the end.

libvlcjni 4 follows the LibVLC 4.0 API rework. Most changes here mirror the
LibVLC ones, described for C in VLC's
[`doc/libvlc/CHANGES-v3-to-v4.md`](https://code.videolan.org/videolan/vlc/-/blob/e175eb550e986e1d10550992b03e4d451a3ec6f2/doc/libvlc/CHANGES-v3-to-v4.md).

**Scope.** "libvlcjni 3" is the event-listener based Java API, as of commit
`a8d53a9` (artifact `4.0.0-eap29`, built on VLC `c84ef1eda4f`). "libvlcjni 4"
is the callback based API, as of commit `8da33a9` (artifact `4.0.0-eap30`,
built on VLC `e175eb550e9`).

---

## 1. Biggest structural changes

Six changes affect the whole API, and most applications:

1. **The `setEventListener()` / `Event` system is gone.** `MediaPlayer`,
   `MediaDiscoverer` and `RendererDiscoverer` now take a `Listener` interface
   at construction. It has one method per event, with typed arguments. `Media`
   has no listener anymore. Its events moved to `MediaPlayer.Listener` and to
   the new `Parser`.

2. **All time values are in microseconds.** libvlcjni 3 returned
   milliseconds from `MediaPlayer.getTime()`, `getLength()`,
   `IMedia.getDuration()`, etc. libvlcjni 4 uses microseconds everywhere, as
   the audio and subtitle delays already did. See §5.

3. **New `Parser` API, and no more `MediaList`.** Parsing and thumbnailing
   moved from `Media` to a separate `Parser` object, which serves many
   concurrent requests. `MediaList` and `IMediaList` are removed:
   `Media.subItems()` returns an `IMedia[]`. See §8.

4. **A `Media` is no longer bound to a `LibVLC` instance.** The `Media`
   constructors and the `IMediaFactory` methods lose their `ILibVLC`
   parameter. Objects that need an instance (`MediaPlayer`, `Parser`, the
   discoverers) take it explicitly.

5. **Playback and parsing APIs are asynchronous now.** The results come through
   the listeners. release() still blocks while the native object stops (§4.1).

6. **A stricter `release()` contract.** `release()` now waits for the running
   listener callback of the object. It must not be called from that object's
   own listener. See §4.1.

---

## 2. Removed APIs

### 2.1 The event system

Removed:

- `org.videolan.libvlc.interfaces.AbstractVLCEvent` and its nested
  `AbstractVLCEvent.Listener`
- `LibVLC.Event`, `ILibVLC.Event`
- `IMedia.Event`, `IMedia.EventListener`, `IMedia.setEventListener()`
- `MediaPlayer.Event`, `MediaPlayer.EventListener`,
  `MediaPlayer.setEventListener()`
- `MediaDiscoverer.Event`, `MediaDiscoverer.EventListener`,
  `MediaDiscoverer.setEventListener()`
- `RendererDiscoverer.Event`,
  `RendererDiscoverer.EventListener`, `RendererDiscoverer.setEventListener()`
- `RendererItem.Event`
- `IMediaList.Event`, `IMediaList.EventListener`
- the generic parameter of `IVLCObject<T>` (now plain `IVLCObject`)

**Migration:** pass a `Listener` to the constructor. See §4 for the
per-object mappings.

### 2.2 Media parsing methods in `Media`

Removed from `Media` and `IMedia`:

- `parse()`, `parse(int flags)`
- `parseAsync()`, `parseAsync(int flags)`, `parseAsync(int flags, int timeout)`
- `getMeta(int id, boolean force)`: use `getMeta(int id)`, which always reads
  the current value now
- `IMedia.Parse` (parse flags)
- `IMedia.ParsedStatus`

`Media.isParsed()` stays.

**Migration:** use the new `Parser` (§8). It handles parsing and
thumbnailing, runs several requests concurrently, and can cancel each one.

### 2.3 `MediaList`

Removed:

- `MediaList`, `IMediaList` and `stubs.StubMediaList`
- `MediaDiscoverer.getMediaList()`

`Media.subItems()` now returns an `IMedia[]` instead of a `MediaList` (§7.3).
The discoverer reports its media through `MediaDiscoverer.Listener` (§4.4). If
you used `new MediaList(libVLC)` as a playlist container, keep a
`List<IMedia>` in your application instead.

### 2.4 `AssetFileDescriptor` APIs

Removed:

- `Media(ILibVLC, AssetFileDescriptor)`
- `MediaPlayer.playAsset(Context, String)`
- `MediaPlayer.play(AssetFileDescriptor)`
- `IMediaFactory.getFromAssetFileDescriptor()`

These read the descriptor through LibVLC media callbacks bound to the Java
`Media`. A player or a parser could still open the media after the `Media`
was released, which was a use-after-free.

**Migration:** `Media(FileDescriptor)` can't replace them for assets: an
`AssetFileDescriptor` usually points into the APK at an offset. Copy the asset
to a file, for example in `Context.getCacheDir()`, and play it with
`new Media(path)`.

### 2.5 Other removals

- `IVLCObject.getLibVLC()` (and `VLCObject.getLibVLC()`, `StubVLCObject.getLibVLC()`):
  keep your own reference to the `ILibVLC`.
- `IMedia.State`: moved to `MediaPlayer.State`, with new values (§6.1).
- `MediaPlayer(IMedia)`: use `MediaPlayer(ILibVLC, IMedia)` (§6.5).
- `RendererDiscoverer(ILibVLC, String)`: the listener is now mandatory (§4.5).
- `IMedia.Stats.sentPackets`, `sentBytes` and `sendBitrate`: LibVLC 4 no
  longer reports them. `latePictures` was added (§6.7).

---

## 3. Renamed APIs and changed signatures

| libvlcjni 3 | libvlcjni 4 |
|---|---|
| `new Media(ILibVLC, String path)` | `new Media(String path)` |
| `new Media(ILibVLC, Uri)` | `new Media(Uri)` |
| `new Media(ILibVLC, FileDescriptor)` | `new Media(FileDescriptor)` |
| `IMediaFactory.getFromLocalPath(ILibVLC, String)` | `IMediaFactory.getFromLocalPath(String)` |
| `IMediaFactory.getFromUri(ILibVLC, Uri)` | `IMediaFactory.getFromUri(Uri)` |
| `IMediaFactory.getFromFileDescriptor(ILibVLC, FileDescriptor)` | `IMediaFactory.getFromFileDescriptor(FileDescriptor)` |
| `new MediaPlayer(IMedia)` | `new MediaPlayer(ILibVLC, IMedia)` or `new MediaPlayer(ILibVLC, IMedia, Listener)` |
| `new MediaPlayer(ILibVLC)` + `setEventListener(l)` | `new MediaPlayer(ILibVLC, Listener)` |
| `void MediaPlayer.stop()` (blocking) | `boolean MediaPlayer.stopAsync()` (§6.2) |
| `long MediaPlayer.setTime(long ms[, boolean fast])` | `int MediaPlayer.setTime(long us[, boolean fast])`: returns 0 on success, -1 on error |
| `IMedia.State` | `MediaPlayer.State` (new values, §6.1) |
| `IMediaList IMedia.subItems()` | `IMedia[] IMedia.subItems()` |
| `new MediaDiscoverer(ILibVLC, String)` + `getMediaList().setEventListener(l, h)` | `new MediaDiscoverer(ILibVLC, String, Listener)` |
| `new RendererDiscoverer(ILibVLC, String)` + `setEventListener(l)` | `new RendererDiscoverer(ILibVLC, String, Listener)` |
| `IVLCObject<T>` | `IVLCObject` |

---

## 4. Listeners: the new event model

### 4.1 Rules common to every listener

- **Passed once, at construction.** A listener can't be replaced or removed
  later. If you used to swap listeners or set `null` to mute events, keep
  that state in your listener instead, for example a field that it checks.
- **Default methods.** Every callback is a `default` method that does
  nothing, so you only override the ones you need. The exceptions are
  mandatory: `RendererDiscoverer.Listener.onItemAdded()`,
  `Parser.ParseListener.onParsed()` and
  `Parser.ThumbnailListener.onThumbnailEnded()`. A listener with a single
  abstract method can be written as a lambda.
- **Main thread.** All callbacks run on the Android main thread, in the order
  LibVLC sent them. There is no `Handler` parameter anymore.
  (`util.MediaBrowser` still accepts one, see §9.)
- **No callback after `release()`.** Callbacks that have not started when
  the final `release()` is called are dropped.
- **Arguments are borrowed.** An `IMedia` or `RendererItem` passed to a
  callback is only guaranteed valid until the callback returns, unless noted
  otherwise. Call `retain()` to keep it, and `release()` it when done.

**`VLCObject.release()` has some strict new contract:**

- It blocks until the listener callback running on the main thread, if
  any, returns, so that the callback's arguments stay valid.
- It must not be called from a listener callback of the same object, as the
  arguments of that callback would be released before it returns. Releasing
  other objects from a callback is fine.
- To avoid a deadlock, don't call it while holding a lock that the listener
  takes, nor from a thread that a running listener waits for.
- It may block while the native object stops. Prefer calling it from a
  background thread for objects that may take a while to stop, like a
  `MediaPlayer`.

### 4.2 Media player: `MediaPlayer.Listener`

```java
public MediaPlayer(ILibVLC libVLC, @Nullable Listener listener);
public MediaPlayer(ILibVLC libVLC, @NonNull IMedia media, @Nullable Listener listener);
```

Mapping of the libvlcjni 3 events:

| libvlcjni 3 (`MediaPlayer.Event`) | libvlcjni 4 (`MediaPlayer.Listener`) |
|---|---|
| `MediaChanged` | `onMediaChanged(IMedia media)` |
| `Opening` | `onStateChanged(State.Opening)` |
| `Buffering`, `getBuffering()` | `onBufferingChanged(float buffering)`: **range [0,1], it was 0 to 100** |
| `Playing` | `onStateChanged(State.Playing)` |
| `Paused` | `onStateChanged(State.Paused)` |
| `Stopped` | `onStateChanged(State.Stopped)` |
| `EndReached` | `onMediaStopping(IMedia media, int reason)` with `reason == StoppingReason.Eos` |
| `EncounteredError` | `onStateChanged(State.Error)`. `onMediaStopping()` then reports `StoppingReason.Error`. |
| `TimeChanged`, `getTimeChanged()` | `onPositionChanged(long time, double position)`: `time` **in microseconds** |
| `PositionChanged`, `getPositionChanged()` | `onPositionChanged(long time, double position)`: `position` is now a `double` |
| `SeekableChanged`, `getSeekable()` | `onCapabilitiesChanged(int oldCapabilities, int newCapabilities)`: seekable if `(newCapabilities & Capability.Seek) != 0` |
| `PausableChanged`, `getPausable()` | `onCapabilitiesChanged(int oldCapabilities, int newCapabilities)`: pausable if `(newCapabilities & Capability.Pause) != 0` |
| `LengthChanged`, `getLengthChanged()` | `onLengthChanged(long length)`: **in microseconds** |
| `Vout`, `getVoutCount()` | `onVoutChanged(int count)` |
| `ESAdded` | `onTrackListChanged(ListAction.Added, int type, String id)` |
| `ESDeleted` | `onTrackListChanged(ListAction.Removed, int type, String id)` |
| `ESSelected` | `onTrackSelectionChanged(int type, String unselectedId, String selectedId)` |
| `RecordChanged`, `getRecording()`, `getRecordPath()` | `onRecordingChanged(boolean recording, String filePath)`: `filePath` is only set when the recording ends |

Track ids are now `String`s, not the old `int` ES ids from
`getEsChangedID()`. They are the ids used by `IMedia.Track.id`,
`MediaPlayer.selectTrack()`, `selectTracks()` and `getTrackFromID()`. A
track update is reported as `ListAction.Updated`.

> **Note on `EndReached`:** with libvlcjni 3 on LibVLC 4, `Event.EndReached`
> was raised whenever the playback stopped: end of stream, error, or user
> stop. It was not raised when `setMedia()` switched media during playback.
> `onMediaStopping()` gives the reason, so check it: `StoppingReason.Eos`,
> `Error` or `User`.
>
> `onMediaStopping()` is also called when `setMedia()` switches media during
> playback, with `StoppingReason.User`. In that case, no
> `onStateChanged(Stopping)` or `onStateChanged(Stopped)` follows, the player
> goes on to `onMediaChanged()` with the new media. So `StoppingReason.User`
> covers both `stopAsync()` and a media switch.

Callbacks with no libvlcjni 3 equivalent:

| Callback | Purpose |
|---|---|
| `onRateChanged(float rate)` | the playback rate changed |
| `onProgramListChanged(int action, int groupId)`, `onProgramSelectionChanged(int unselected, int selected)` | programs |
| `onTitlesChanged()`, `onTitleSelectionChanged(Title, int index)` | titles, see `getTitles()` |
| `onChapterSelectionChanged(Title, int titleIndex, Chapter, int chapterIndex)` | chapters |
| `onScreenshotTaken(String filePath)` | a screenshot was saved |
| `onMediaParsed(IMedia)` | the player parsed the current media (once, unless a `Parser` parsed it before) |
| `onMediaMetaChanged(IMedia)` | the player updated the media metadata, see `IMedia.getMeta()` |
| `onMediaSubItemsChanged(IMedia)` | the player added sub items to the media, see `IMedia.subItems()` |
| `onMediaAttachmentsAdded(IMedia, Picture[])` | new attachments (cover art…), possibly several times per playback |
| `onNextFrameStatus(int)`, `onPreviousFrameStatus(int)` | result of `nextFrame()` / `previousFrame()` (§6.6) |
| `onCorkChanged(boolean corked)` | the audio output was corked (e.g. audio focus loss) or uncorked |
| `onAudioVolumeChanged(float)`, `onAudioMuteChanged(boolean)`, `onAudioDeviceChanged(String)` | audio output changes |

New constant classes used by the callbacks:

- `MediaPlayer.Capability`: bit field of `Seek`, `Pause`, `ChangeRate`, `Rewind`.
- `MediaPlayer.ListAction`: `Added`, `Removed`, `Updated`.
- `MediaPlayer.StoppingReason`: `Error`, `Eos`, `User`.
- `MediaPlayer.State`: see §6.1.

libvlcjni 3:
```java
final MediaPlayer mp = new MediaPlayer(libVLC);
mp.setEventListener(event -> {
    switch (event.type) {
        case MediaPlayer.Event.Playing:
            onPlaying();
            break;
        case MediaPlayer.Event.TimeChanged:
            updateTime(event.getTimeChanged());            // ms
            break;
        case MediaPlayer.Event.Buffering:
            showBuffering(event.getBuffering());           // 0..100
            break;
        case MediaPlayer.Event.SeekableChanged:
            setSeekable(event.getSeekable());
            break;
        case MediaPlayer.Event.EndReached:
            onEnd();
            break;
        case MediaPlayer.Event.EncounteredError:
            onError();
            break;
    }
});
final Media media = new Media(libVLC, uri);
mp.setMedia(media);
media.release();
mp.play();
```

libvlcjni 4:
```java
final MediaPlayer mp = new MediaPlayer(libVLC, new MediaPlayer.Listener() {
    @Override
    public void onStateChanged(int state) {
        if (state == MediaPlayer.State.Playing)
            onPlaying();
        else if (state == MediaPlayer.State.Error)
            onError();
    }

    @Override
    public void onPositionChanged(long time, double position) {
        updateTime(time / 1000);                           // us -> ms
    }

    @Override
    public void onBufferingChanged(float buffering) {
        showBuffering(buffering * 100f);                   // [0;1] -> %
    }

    @Override
    public void onCapabilitiesChanged(int oldCapabilities, int newCapabilities) {
        setSeekable((newCapabilities & MediaPlayer.Capability.Seek) != 0);
    }

    @Override
    public void onMediaStopping(@NonNull IMedia media, int reason) {
        if (reason == MediaPlayer.StoppingReason.Eos)
            onEnd();
    }
});
final Media media = new Media(uri);
mp.setMedia(media);
media.release();
mp.play();
```

### 4.3 Media events

`Media` has no listener anymore. Each libvlcjni 3 `IMedia.Event` has a new
source:

| libvlcjni 3 (`IMedia.Event`) | libvlcjni 4 |
|---|---|
| `MetaChanged`, `getMetaId()` | `MediaPlayer.Listener.onMediaMetaChanged(IMedia)` while playing, or `Parser.ParseListener.onParsed()`. The callback doesn't say which meta changed, read the metas you need again. |
| `SubItemAdded`, `SubItemTreeAdded` | `MediaPlayer.Listener.onMediaSubItemsChanged(IMedia)` while playing, or `onParsed()`; then call `IMedia.subItems()` |
| `DurationChanged` | `MediaPlayer.Listener.onLengthChanged(long)` while playing, or `IMedia.getDuration()` after `onParsed()` |
| `ParsedChanged`, `getParsedStatus()` | `Parser.ParseListener.onParsed(Task, int status)`, or `MediaPlayer.Listener.onMediaParsed(IMedia)` when the player parses it |

### 4.4 Media discoverer: `MediaDiscoverer.Listener`

```java
public MediaDiscoverer(ILibVLC libVLC, String name, @Nullable Listener listener);
```

| libvlcjni 3 | libvlcjni 4 |
|---|---|
| `getMediaList()`, then `IMediaList.Event.ItemAdded` | `onMediaAdded(@Nullable IMedia parent, @NonNull IMedia media)` |
| `IMediaList.Event.ItemDeleted` | `onMediaRemoved(@NonNull IMedia media)` |
| `IMediaList.Event.EndReached` | none: LibVLC 4 no longer reports it |
| `MediaDiscoverer.Event.Started` / `Ended` | none: use the return value of `start()` |

`parent` is the discovered media that contains `media`, or `null` for a top
level media. Media given to the callbacks are owned by the discoverer: they
stay valid until `onMediaRemoved()` returns for them or until the discoverer
is released. Call `retain()` to keep one longer.

libvlcjni 3:
```java
final MediaDiscoverer md = new MediaDiscoverer(libVLC, "upnp");
final MediaList ml = md.getMediaList();
ml.setEventListener(event -> {
    switch (event.type) {
        case MediaList.Event.ItemAdded:   onAdded(event.media); break;
        case MediaList.Event.ItemDeleted: onRemoved(event.media); break;
    }
}, handler);
ml.release();
md.start();
```

libvlcjni 4:
```java
final MediaDiscoverer md = new MediaDiscoverer(libVLC, "upnp", new MediaDiscoverer.Listener() {
    @Override
    public void onMediaAdded(@Nullable IMedia parent, @NonNull IMedia media) {
        onAdded(media);
    }

    @Override
    public void onMediaRemoved(@NonNull IMedia media) {
        onRemoved(media);
    }
});
md.start();
```

### 4.5 Renderer discoverer: `RendererDiscoverer.Listener`

```java
public RendererDiscoverer(ILibVLC libVLC, String name, @NonNull Listener listener);
```

| libvlcjni 3 (`RendererDiscoverer.Event`) | libvlcjni 4 (`RendererDiscoverer.Listener`) |
|---|---|
| `ItemAdded`, `getItem()` | `onItemAdded(@NonNull RendererItem item)`: **mandatory** |
| `ItemDeleted`, `getItem()` | `onItemRemoved(@NonNull RendererItem item)`: optional |

The listener can't be `null` (`IllegalArgumentException`). Items are owned by
the discoverer, they stay valid until `onItemRemoved()` returns for them or
until the discoverer is released. Call `retain()` to keep one longer.

libvlcjni 3:
```java
final RendererDiscoverer rd = new RendererDiscoverer(libVLC, name);
rd.setEventListener(event -> {
    switch (event.type) {
        case RendererDiscoverer.Event.ItemAdded:   onAdded(event.getItem()); break;
        case RendererDiscoverer.Event.ItemDeleted: onRemoved(event.getItem()); break;
    }
});
rd.start();
```

libvlcjni 4:
```java
final RendererDiscoverer rd = new RendererDiscoverer(libVLC, name, new RendererDiscoverer.Listener() {
    @Override
    public void onItemAdded(@NonNull RendererItem item) {
        onAdded(item);
    }

    @Override
    public void onItemRemoved(@NonNull RendererItem item) {
        onRemoved(item);
    }
});
rd.start();
```

---

## 5. Microsecond unit

Every time value is now in microseconds. In libvlcjni 3, most were in
milliseconds:

| API | libvlcjni 3 | libvlcjni 4 |
|---|---|---|
| `MediaPlayer.getTime()` | ms | us |
| `MediaPlayer.setTime(long time[, boolean fast])` | ms | us |
| `MediaPlayer.getLength()` | ms | us |
| `MediaPlayer.Title.duration` | ms | us |
| `MediaPlayer.Chapter.timeOffset`, `MediaPlayer.Chapter.duration` | ms | us |
| `IMedia.getDuration()` | ms | us |
| `Event.getTimeChanged()` → `Listener.onPositionChanged(time, …)` | ms | us |
| `Event.getLengthChanged()` → `Listener.onLengthChanged(length)` | ms | us |
| `parseAsync(flags, timeout)` → `Parser.Config.timeout` | ms | us |
| `Parser.ThumbnailRequest.seekToTime()`, `Picture.time` | (new) | us |
| `MediaPlayer.get/setAudioDelay()`, `get/setSpuDelay()` | us | us (unchanged) |

Review every place where your code passes times to other components (UI,
databases, schedulers, `android.media` APIs, etc).

`org.videolan.libvlc.media.MediaPlayer`, the `android.media.MediaPlayer`-like
wrapper, keeps returning milliseconds from `getCurrentPosition()` and
`getDuration()`.

---

## 6. MediaPlayer changes

### 6.1 Player states

`IMedia.State` moved to `MediaPlayer.State` and **its values changed**:

| libvlcjni 3 `IMedia.State` | Value | libvlcjni 4 `MediaPlayer.State` | Value |
|---|---|---|---|
| `NothingSpecial` | 0 | `NothingSpecial` | 0 |
| `Opening` | 1 | `Opening` | 1 |
| (`Buffering`, deprecated) | 2 | none: use `onBufferingChanged()` | |
| `Playing` | 3 | `Playing` | 2 |
| `Paused` | 4 | `Paused` | 3 |
| `Stopped` | 5 | `Stopped` | 4 |
| `Ended` | 6 | `Stopping` | 5 |
| `Error` | 7 | `Error` | 6 |
| `MAX` | 8 | `MAX` | 7 |

Use the named constants, both with `getPlayerState()` and
`onStateChanged()`. LibVLC 4 has no "ended" state. A media that ends goes
`Stopping`, then `Stopped`, and `onMediaStopping()` reports `StoppingReason.Eos`.

### 6.2 `stop()` is now `stopAsync()`

`stop()` blocked until the player was stopped. `stopAsync()` returns at once:

- `true`: the player is stopping. `onStateChanged(State.Stopped)` follows
  once it is stopped.
- `false`: the player was not started (before `play()`, after the media ended
  or failed) or is already stopping. The call does nothing and no `Stopped`
  state follows.

Code that relied on the player being stopped when `stop()` returned must
continue from `onStateChanged(State.Stopped)` instead. **Don't wait for it on
the main thread**, the callback runs on the main thread, so that would
deadlock.

Calling `stopAsync()` just before `release()` is fine, `release()` waits for
the player to stop.

### 6.3 `getMedia()` and `hasMedia()` follow LibVLC

In libvlcjni 3, `getMedia()` returned the last `IMedia` passed to `setMedia()`,
which the Java player cached. In libvlcjni 4, `getMedia()` and `hasMedia()` queries
LibVLC. LibVLC switches media asynchronously, so **after `setMedia()`,
`getMedia()` keeps returning the previous media until
`Listener.onMediaChanged()` reports the switch**.

`getMedia()` still returns a retained media that you must `release()`. It is
the same Java object you passed to `setMedia()` as long as you hold a
reference to it (see §7.5).

### 6.4 `setTime()` returns a status

`setTime(long time[, boolean fast])` takes microseconds and returns an `int`:
0 on success, -1 on error. In libvlcjni 3 it returned a meaningless `long`.

### 6.5 Constructors

| libvlcjni 3 | libvlcjni 4 |
|---|---|
| `MediaPlayer(ILibVLC)` | `MediaPlayer(ILibVLC)` (no listener), `MediaPlayer(ILibVLC, Listener)` |
| `MediaPlayer(IMedia)`: used the media's instance | `MediaPlayer(ILibVLC, IMedia)`, `MediaPlayer(ILibVLC, IMedia, Listener)` |

### 6.6 New methods and fixes

- `nextFrame()` and `previousFrame()` step frame by frame. Their result is
  reported by `Listener.onNextFrameStatus()` and `onPreviousFrameStatus()`:
  0 on success, or a negative errno value.
- `getTrackFromID(String id)` now works. In libvlcjni 3 it threw
  `UnsatisfiedLinkError` because the native method was missing.

### 6.7 `IMedia.Stats`

`IMedia.Stats` follows `libvlc_media_stats_t` from LibVLC 4: `sentPackets`,
`sentBytes` and `sendBitrate` are removed, and `latePictures` is added. The
constructor changed to match, for code that builds `Stats` itself (for
example in tests).

---

## 7. Media changes

### 7.1 No `LibVLC` instance

```java
// libvlcjni 3
final Media media = new Media(libVLC, uri);
// libvlcjni 4
final Media media = new Media(uri);
```

A `Media` can be created before any `LibVLC` instance: the native libraries
are loaded on first use. The same applies to `IMediaFactory`:
`factory.getFromUri(libVLC, uri)` becomes `factory.getFromUri(uri)`.

### 7.2 Getters read the native media

libvlcjni 3 cached metas, duration and type in the Java `Media`. libvlcjni 4
reads them from LibVLC on each call, so they always reflect the latest
parsing or playback. As a consequence:

- `getMeta(int id, boolean force)` is gone: `getMeta(int id)` always returns
  the current value.
- After `release()`, `getMeta()` returns `null`, `getDuration()` returns 0
  and `getType()` returns `Type.Unknown`. In libvlcjni 3 they could still
  return cached values. Read what you need before releasing the media.
  `getUri()` keeps working after `release()`.

### 7.3 `subItems()` returns an array

```java
// libvlcjni 3
final IMediaList list = media.subItems();
for (int i = 0; i < list.getCount(); ++i) {
    final IMedia item = list.getMediaAt(i);
    use(item);
    item.release();
}
list.release();

// libvlcjni 4
for (IMedia item : media.subItems()) {
    use(item);
    item.release();
}
```

- Each element is retained: release every one of them.
- The array is a snapshot. It doesn't update when sub items are added. Call
  `subItems()` again after `Parser.ParseListener.onParsed()` or
  `MediaPlayer.Listener.onMediaSubItemsChanged()`.
- Parsing or playing the media again replaces its sub items with new
  objects.
- It is never `null`: it is empty if there are no sub items, or if the media
  is released.

### 7.4 `isParsed()`

`isParsed()` now asks LibVLC (`libvlc_media_is_parsed()`), instead of a flag
kept in the Java `Media`. It returns `true` once a `Parser` or a
`MediaPlayer` parsed the media.

### 7.5 One Java `Media` per native media

While you hold a reference to a `Media`, every API that returns the same
native media returns **that same Java object**, retained: `MediaPlayer.getMedia()`,
the `MediaPlayer.Listener` callbacks, `Media.subItems()` and the
`MediaDiscoverer.Listener` callbacks. So `mp.getMedia() == myMedia` works.

Once you release your last reference, a new Java `Media` is created for the
same native media the next time one is needed. `Media` doesn't override
`equals()`, so if you don't hold a reference, compare media with `getUri()`
instead.

---

## 8. The new `Parser` API

`Parser` replaces `Media.parse*()` and adds thumbnailing. It owns its own
worker threads and runs many parse and thumbnail requests concurrently.
Create one per `LibVLC` instance and reuse it.

### 8.1 Lifetime

```java
final Parser.Config config = new Parser.Config();
config.maxParserThreads = 0;       // 0 = default (1 thread)
config.maxThumbnailerThreads = 0;  // 0 = default (1 thread)
config.timeout = -1;               // in us; -1 (default) = "preparse-timeout"
                                   // option, 0 = no timeout
final Parser parser = new Parser(libVLC, config);  // or new Parser(libVLC)
/* ... */
parser.release();
```

`release()` cancels all tasks and waits for the worker threads. **The
listeners of unfinished tasks are not called after `release()`.** Clean up
their resources once `release()` returns.

### 8.2 Parse a media

libvlcjni 3:
```java
media.setEventListener(event -> {
    if (event.type == IMedia.Event.ParsedChanged
            && event.getParsedStatus() == IMedia.ParsedStatus.Done)
        onParsed(media);
});
media.parseAsync(IMedia.Parse.ParseNetwork | IMedia.Parse.FetchLocal);
```

libvlcjni 4:
```java
final Parser.Task task = parser.parse(
        new Parser.ParseRequest(media)
                .setFlags(Parser.Flags.Parse | Parser.Flags.FetchLocal),
        (t, status) -> {
            if (status == Parser.Status.Done)
                onParsed(t.getMedia());
        });
if (task == null)
    onParseError();
```

`parse()` returns `null` if the request can't be started; the listener is
then never called. Otherwise the listener is called exactly once, unless the
parser is released first (§8.1). It runs on the main thread, and may run
before `parse()` returns: use the `Task` it
receives, not a field assigned from `parse()`'s return value. The task holds
a reference on the media until it finishes, so you may release your own
reference right after `parse()`. `onAttachmentsAdded(Task, Picture[])` is an
optional callback, called before `onParsed()` when attachments (such as
cover art) are found.

A media that was already parsed is parsed again (libvlcjni 3 ignored the
request), since its metadata may have changed.

**Parse flags changed values** (`IMedia.Parse` → `Parser.Flags`):

| libvlcjni 3 `IMedia.Parse` | Value | libvlcjni 4 `Parser.Flags` | Value |
|---|---|---|---|
| `ParseLocal` | 0x01 | `Parse` | 0x01 |
| `ParseNetwork` | 0x02 | `Parse` (local and network media alike) | 0x01 |
| `ParseForced` | 0x04 | none: re-parsing is always allowed | |
| `FetchLocal` | 0x08 | `FetchLocal` | 0x02 |
| `FetchNetwork` | 0x10 | `FetchNetwork` | 0x04 |
| `DoInteract` | 0x20 | `DoInteract` | 0x08 |

Flags 0 means `Parse`. `Media.parse()` and `parseAsync()` without flags used
`FetchLocal`: use `Parse | FetchLocal` for the same result.

**Parse statuses changed values** (`IMedia.ParsedStatus` → `Parser.Status`):

| libvlcjni 3 `IMedia.ParsedStatus` | Value | libvlcjni 4 `Parser.Status` | Value |
|---|---|---|---|
| `Skipped` | 1 | none: no longer reported | |
| `Failed` | 2 | `Failed` | 0 |
| `Timeout` | 3 | `Timeout` | 1 |
| (none) | | `Cancelled` | 2 |
| `Done` | 4 | `Done` | 3 |

### 8.3 Replacing the synchronous `parse()`

There is no synchronous parse anymore. If you need one, wait for the
listener **from a background thread**. The listener runs on the main thread,
so waiting on the main thread would deadlock:

```java
@WorkerThread
static int parseSync(Parser parser, IMedia media, int flags, long timeoutMs)
        throws InterruptedException {
    final CountDownLatch done = new CountDownLatch(1);
    final int[] status = { Parser.Status.Failed };
    final Parser.Task task = parser.parse(new Parser.ParseRequest(media).setFlags(flags),
            (t, s) -> { status[0] = s; done.countDown(); });
    if (task == null)
        return Parser.Status.Failed;
    /* Bounded: the listener is never called if the parser is released */
    if (!done.await(timeoutMs, TimeUnit.MILLISECONDS)) {
        task.cancel();
        return Parser.Status.Timeout;
    }
    return status[0];
}
```

### 8.4 Generate a thumbnail

Thumbnailing is new in libvlcjni 4:

```java
final Parser.Task task = parser.thumbnail(
        new Parser.ThumbnailRequest(media)
                .setSize(320, 0, false)            // height from the aspect ratio
                .setPictureType(Picture.Type.Png)
                .seekToTime(10_000_000L,           // 10 s, in us
                            Parser.ThumbnailRequest.SeekSpeed.Fast),
        (t, picture) -> {
            if (picture == null)
                return;                            // error, timeout or cancelled
            final Bitmap bitmap = BitmapFactory.decodeByteArray(
                    picture.buffer, 0, picture.buffer.length);
            show(bitmap);
        });
```

`ThumbnailRequest` also offers `seekToPosition(double, int)` and
`setHwDecoding(boolean)`. `setSize(0, 0, …)`, the default, keeps the media
size. Like `parse()`, `thumbnail()` returns `null` if the request can't be
started.

### 8.5 Cancelling

- `Task.cancel()` cancels one task. Its listener is still called, with
  `Parser.Status.Cancelled` for a parse, or a `null` picture for a
  thumbnail.
- `Parser.cancelAll()` cancels every task and returns how many were
  cancelled.
- `Task.getMedia()` returns the media of the task. It is valid until the
  listener returns.

### 8.6 `Picture`

`Picture` is the image type used for thumbnails and attachments
(`Parser.ParseListener.onAttachmentsAdded()`,
`MediaPlayer.Listener.onMediaAttachmentsAdded()`). It is a plain Java object
with `type` (`Picture.Type.Argb`, `Png`, `Jpg`, `WebP`, `Rgba`), `width`,
`height`, `stride` (raw types only), `time` (in us) and `buffer`. The buffer
holds encoded data for `Png`, `Jpg` and `WebP`, and raw pixels (padding
included) for `Argb` and `Rgba`. It needs no release.

---

## 9. `util.MediaBrowser`

The public API of `MediaBrowser` doesn't change, apart from the
`IMediaFactory` changes, but its behavior does:

- **Browsing uses `Parser`.** `browse()` reports every item with
  `onMediaAdded(index, media)` once parsing finishes, then calls
  `onBrowseEnd()`. In libvlcjni 3, items arrived one by one while the
  `MediaList` was filled. If parsing fails or times out, only `onBrowseEnd()`
  is called.
- **Network discovery has no end.** After `discoverNetworkShares()`,
  `onBrowseEnd()` is not called. That was already true in practice in
  libvlcjni 3, and LibVLC 4 removed the event entirely. Show items as they
  come, with a timeout of your own if needed.
- **`onMediaRemoved(index, media)`** gets a media that is valid until the
  callback returns. Call `retain()` to keep it. In libvlcjni 3 it got an
  already released media.
- **Thread safety.** The methods are no longer `@MainThread` and can be
  called from any thread. `browse()` and `discoverNetworkShares()` do nothing
  after `release()`, or when they lose a race with it. They don't throw.
  Calling `release()` twice still throws `IllegalStateException`.
- Events not delivered yet are dropped when a new `browse()`,
  `discoverNetworkShares()` or `changeEventListener()` call resets the
  browser.
- Callbacks still run on the `Handler` given to the constructor, or on the
  main thread.

---

## 10. Implementing the interfaces

If you implement the `interfaces` yourself, for example as test doubles, or
register your own `IMediaFactory` with `FactoryManager`:

- `IVLCObject` is no longer generic and has no `getLibVLC()` anymore.
- `ILibVLC` has no `Event` class anymore.
- `IMedia`: remove `parse(…)`, `parseAsync(…)`, `getMeta(int, boolean)` and
  `setEventListener(…)`, and return `IMedia[]` from `subItems()`. `IMedia.Event`,
  `EventListener`, `State`, `Parse` and `ParsedStatus` are gone, and the
  `Stats` constructor changed (§6.7).
- `IMediaFactory`: drop the `ILibVLC` parameter, and remove
  `getFromAssetFileDescriptor()`.
- The `stubs` classes changed the same way: `StubMedia(String)`,
  `StubMedia(Uri)` and `StubMedia(FileDescriptor)` lose the `ILibVLC`
  parameter, and `StubMediaList` is gone.

---

## 11. Migration checklist

Work through these in order. Each step makes more of your code compile:

1. **Replace the event listeners.**
   - Remove every `setEventListener()` call and every switch on `event.type`.
   - Pass a `MediaPlayer.Listener`, `MediaDiscoverer.Listener` or
     `RendererDiscoverer.Listener` to the constructor, and translate each
     handler with the tables in §4.
   - Remove the `IVLCObject<…>` type arguments and the `AbstractVLCEvent`
     imports.

2. **Update object construction.**
   - `new Media(libVLC, x)` → `new Media(x)`; the same for `IMediaFactory`.
   - `new MediaPlayer(media)` → `new MediaPlayer(libVLC, media[, listener])`.
   - `new MediaDiscoverer(libVLC, name)` + `getMediaList()` →
     `new MediaDiscoverer(libVLC, name, listener)`.
   - `new RendererDiscoverer(libVLC, name)` →
     `new RendererDiscoverer(libVLC, name, listener)`.
   - Replace `getLibVLC()` calls with your own reference to the instance.

3. **Switch times to microseconds.** Audit every use of `getTime()`,
   `setTime()`, `getLength()`, `getDuration()`, `Title.duration` and
   `Chapter.timeOffset`/`duration` (§5).

4. **Port parsing.** Replace `parse()` / `parseAsync()` with a shared
   `Parser`, and remap the parse flags and statuses (§8.2). Never wait for a
   parse on the main thread.

5. **Replace `MediaList`.** Use `IMedia[] subItems()` and release each
   element. Use `MediaDiscoverer.Listener` for discovered media (§4.4, §7.3).

6. **Make stopping asynchronous.** `stop()` → `stopAsync()`, and continue
   from `onStateChanged(State.Stopped)` (§6.2).

7. **Update the states.** `IMedia.State` → `MediaPlayer.State`; drop `Ended`
   and `Buffering`, and handle `Stopping` (§6.1).

8. **Review the media lifetimes.**
   - Don't read metas after releasing a media (§7.2).
   - Don't expect `getMedia()` to return the new media right after
     `setMedia()` (§6.3).
   - Retain callback arguments you keep after the callback (§4.1).

9. **Review the `release()` calls.** Never release an object from its own
   listener; release players from a background thread; don't hold a lock
   that a listener takes (§4.1).

10. **Remove the `AssetFileDescriptor` uses** (§2.4).

11. **Fix the remaining value changes:** buffering is now [0;1] (§4.2), track
    ids are `String`s, `Stats` has no `sent*` fields (§6.7).

---

## 12. Reference: sample code

The instrumented tests exercise the new APIs:

- [`MediaPlayerTest.java`](libvlc/src/androidTest/java/org/videolan/libvlc/MediaPlayerTest.java):
  `MediaPlayer.Listener`, media changes, tracks, programs, titles, chapters
  and sub items
- [`ParserTest.java`](libvlc/src/androidTest/java/org/videolan/libvlc/ParserTest.java):
  parse statuses, timeouts and sub items

[`util/MediaBrowser.java`](libvlc/src/main/java/org/videolan/libvlc/util/MediaBrowser.java)
shows how to use `Parser` and `MediaDiscoverer` from any thread, and how to
release them without deadlocks.

For more details, read the Javadoc of each listener method, and the LibVLC
documentation of the matching C callbacks.
