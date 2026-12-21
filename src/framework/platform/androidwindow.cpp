/*
 * Copyright (c) 2010-2014 OTClient <https://github.com/edubart/otclient>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#ifdef ANDROID

#include "androidwindow.h"
#include "androidmanager.h"
#include <game-activity/native_app_glue/android_native_app_glue.h>
#include "framework/core/clock.h"
#include <framework/core/eventdispatcher.h>
#include <android/log.h>
#define ALOGD(...) __android_log_print(ANDROID_LOG_DEBUG, "OTClientMobile", __VA_ARGS__)

AndroidWindow& g_androidWindow = (AndroidWindow&) g_window;

AndroidWindow::AndroidWindow() {
    m_minimumSize = Size(600, 480);
    m_size = Size(600, 480);

    m_keyMap[AndroidWindow::KEY_ENTER] = Fw::KeyEnter;
    m_keyMap[AndroidWindow::KEY_BACKSPACE] = Fw::KeyBackspace;
}

AndroidWindow::~AndroidWindow() {
    internalDestroyGLContext();
}

AndroidWindow::KeyCode AndroidWindow::NativeEvent::getKeyCodeFromInt(int keyCode) {
    switch (keyCode) {
        case 66:
            return KEY_ENTER;
        case 67:
            return KEY_BACKSPACE;
        default:
            return KEY_UNDEFINED;
    }
}

AndroidWindow::EventType AndroidWindow::NativeEvent::getEventTypeFromInt(int actionType) {
    switch (actionType) {
        case 0:
            return TOUCH_DOWN;
        case 1:
            return TOUCH_UP;
        case 2:
            return TOUCH_MOTION;
        case 3:
            return TOUCH_LONGPRESS;
        default:
            return EVENT_UNDEFINED;
    }
}

void AndroidWindow::internalInitGL() {
    internalCheckGL();
    internalChooseGL();
    internalCreateGLSurface();
    internalCreateGLContext();
}

void AndroidWindow::internalCheckGL() {
    if (m_eglDisplay != EGL_NO_DISPLAY) {
        return;
    }

    m_eglDisplay = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if(m_eglDisplay == EGL_NO_DISPLAY)
        g_logger.fatal("EGL not supported");

    if(!eglInitialize(m_eglDisplay, NULL, NULL))
        g_logger.fatal("Unable to initialize EGL");
}

void AndroidWindow::internalChooseGL() {
    static int attrList[] = {
#if OPENGL_ES>=3
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
#elif OPENGL_ES==2
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
#else
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES_BIT,
#endif
        EGL_RED_SIZE, 4,
        EGL_GREEN_SIZE, 4,
        EGL_BLUE_SIZE, 4,
        EGL_ALPHA_SIZE, 4,
        EGL_NONE
    };

    EGLint numConfig;

    if(!eglChooseConfig(m_eglDisplay, attrList, &m_eglConfig, 1, &numConfig))
        g_logger.fatal("Failed to choose EGL config");

    if(numConfig != 1)
        g_logger.warning("Didn't got the exact EGL config");

    EGLint vid;
    if(!eglGetConfigAttrib(m_eglDisplay, m_eglConfig, EGL_NATIVE_VISUAL_ID, &vid))
        g_logger.fatal("Unable to get visual EGL visual id");
}

void AndroidWindow::internalCreateGLContext() {
    if (m_eglContext != EGL_NO_CONTEXT) {
        return;
    }

    EGLint attrList[] = {
#if OPENGL_ES>=3
        EGL_CONTEXT_CLIENT_VERSION, 3,
#elif OPENGL_ES==2
        EGL_CONTEXT_CLIENT_VERSION, 2,
#else
        EGL_CONTEXT_CLIENT_VERSION, 1,
#endif
        EGL_NONE
    };

    m_eglContext = eglCreateContext(m_eglDisplay, m_eglConfig, EGL_NO_CONTEXT, attrList);
    if(m_eglContext == EGL_NO_CONTEXT )
        g_logger.fatal("Unable to create EGL context: {}", eglGetError());

    internalConnectSurface();
}

void AndroidWindow::internalConnectSurface() {
    if (!eglMakeCurrent(m_eglDisplay, m_eglSurface, m_eglSurface, m_eglContext))
        g_logger.fatal("Unable to connect EGL context into Android native window");
}

void AndroidWindow::internalDestroyGLContext() {
    if(m_eglDisplay) {
        eglMakeCurrent(m_eglDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);

        internalDestroySurface();

        if(m_eglContext) {
            eglDestroyContext(m_eglDisplay, m_eglContext);
            m_eglContext = EGL_NO_CONTEXT;
        }

        eglTerminate(m_eglDisplay);
        m_eglDisplay = EGL_NO_DISPLAY;
    }
}

void AndroidWindow::internalDestroySurface() {
    if (m_eglSurface) {
        eglDestroySurface(m_eglDisplay, m_eglSurface);
        m_eglSurface = EGL_NO_SURFACE;
    }
}

void AndroidWindow::internalCreateGLSurface() {
    if (m_eglSurface != EGL_NO_SURFACE) {
        return;
    }

    m_eglSurface = eglCreateWindowSurface(m_eglDisplay, m_eglConfig, m_app->window, NULL);
    if(m_eglSurface == EGL_NO_SURFACE)
        g_logger.fatal("Unable to create EGL surface: {}", eglGetError());
}

void AndroidWindow::queryGlSize() {
    // Surface may not be created yet during early CONFIG_CHANGED events
    if (m_eglDisplay == EGL_NO_DISPLAY || m_eglSurface == EGL_NO_SURFACE) {
        return;
    }

    int width, height;
    if (EGL_FALSE == eglQuerySurface(m_eglDisplay, m_eglSurface, EGL_WIDTH, &width) ||
        EGL_FALSE ==  eglQuerySurface(m_eglDisplay, m_eglSurface, EGL_HEIGHT, &height)) {
        g_logger.fatal("Unable to query surface to get width and height");
    }
    m_size = Size(width, height);
}

void AndroidWindow::terminate() {
    m_visible = false;
    internalDestroyGLContext();
}

void AndroidWindow::poll() {
    handleNativeEvents();

    while( !m_events.empty() ) {
        m_currentEvent = m_events.front();

        switch( m_currentEvent.type ) {
            case TEXTINPUT:
                processTextInput();
                break;
            case TOUCH_DOWN:
            case TOUCH_LONGPRESS:
            case TOUCH_UP:
                processFingerDownAndUp();
                break;
            case TOUCH_CANCEL:
                processTouchCancel();
                break;
            case TOUCH_MOTION:
                processFingerMotion();
            case KEY_DOWN:
            case KEY_UP:
            case EVENT_UNDEFINED:
                processKeyDownOrUp();
                break;
        }

        m_events.pop();
    }

    fireKeysPress();
}

void AndroidWindow::processKeyDownOrUp() {
    if(m_currentEvent.type == KEY_DOWN || m_currentEvent.type == KEY_UP) {
        Fw::Key keyCode = Fw::KeyUnknown;
        KeyCode key = m_currentEvent.keyCode;

        if(m_keyMap.find(key) != m_keyMap.end())
            keyCode = m_keyMap[key];

        if(m_currentEvent.type == KEY_DOWN)
            processKeyDown(keyCode);
        else if(m_currentEvent.type == KEY_UP)
            processKeyUp(keyCode);
    }
}

void AndroidWindow::processTextInput() {
    std::string text = m_currentEvent.text;
    KeyCode keyCode = m_currentEvent.keyCode;

    if(text.length() == 0 || keyCode == KEY_ENTER || keyCode == KEY_BACKSPACE)
        return;

    if(m_onInputEvent) {
        m_inputEvent.reset(Fw::KeyTextInputEvent);
        m_inputEvent.keyText = text;
        m_onInputEvent(m_inputEvent);
    }
}

void AndroidWindow::processFingerDownAndUp() {
    bool isTouchdown = m_currentEvent.type == TOUCH_DOWN;

    Fw::MouseButton mouseButton = Fw::MouseLeftButton;

    m_inputEvent.reset();
    m_inputEvent.type = (isTouchdown) ? Fw::MousePressInputEvent : Fw::MouseReleaseInputEvent;
    m_inputEvent.mouseButton = mouseButton;

    if (isTouchdown) {
        m_lastPress = g_clock.millis();
        m_mouseButtonStates |= 1 << mouseButton;
    } else if (m_currentEvent.type == TOUCH_UP) {
        if (!m_isDragging && stdext::millis() > m_lastPress + 500) {
            // Long-press: remap to right-click and clear left button state
            m_mouseButtonStates &= ~(1 << Fw::MouseLeftButton);
            mouseButton = Fw::MouseRightButton;
            m_inputEvent.mouseButton = mouseButton;
        }
        m_isDragging = false;
        g_dispatcher.addEvent([this, mouseButton] { m_mouseButtonStates &= ~(1 << mouseButton); });
    }

    handleInputEvent();
}

void AndroidWindow::processFingerMotion() {
    static Point lastMousePos(-1, -1);
    static const int dragThreshold = 15; // Increased for touch (was 5, too sensitive)

    m_inputEvent.reset();
    m_inputEvent.type = Fw::MouseMoveInputEvent;

    Point newMousePos(m_currentEvent.x / m_displayDensity, m_currentEvent.y / m_displayDensity);

    if (lastMousePos.x != -1 && lastMousePos.y != -1) {
        int dx = std::abs(newMousePos.x - lastMousePos.x);
        int dy = std::abs(newMousePos.y - lastMousePos.y);

        if (dx > dragThreshold || dy > dragThreshold) {
            m_isDragging = true;
        }
    }
    lastMousePos = newMousePos;

    handleInputEvent();
}

void AndroidWindow::handleInputEvent() {
    Point newMousePos(m_currentEvent.x / m_displayDensity, m_currentEvent.y / m_displayDensity);
    m_inputEvent.mouseMoved = newMousePos - m_inputEvent.mousePos;
    m_inputEvent.mousePos = newMousePos;

    if (m_onInputEvent)
        m_onInputEvent(m_inputEvent);
}

void AndroidWindow::swapBuffers() {
    if (m_eglDisplay == EGL_NO_DISPLAY || m_eglSurface == EGL_NO_SURFACE)
        return;

    if (!eglSwapBuffers(m_eglDisplay, m_eglSurface)) {
        EGLint error = eglGetError();
        if (error == EGL_BAD_SURFACE || error == EGL_BAD_NATIVE_WINDOW) {
            // Surface was lost (e.g. during config change), try to recreate
            internalDestroySurface();
            if (m_app->window != nullptr) {
                internalCreateGLSurface();
                internalConnectSurface();
                queryGlSize();
            }
        }
    }
}

void AndroidWindow::setVerticalSync(bool enable) {
    eglSwapInterval(m_eglDisplay, enable ? 1 : 0);
}

std::string AndroidWindow::getClipboardText() {
    return g_androidManager.getClipboardText();
}

void AndroidWindow::setClipboardText(const std::string_view text) {
    g_androidManager.setClipboardText(std::string(text));
}

Size AndroidWindow::getDisplaySize() {
    return m_size;
}

std::string AndroidWindow::getPlatformType() {
    return "ANDROID-EGL";
}

/* Does not apply to Android */
void AndroidWindow::init() {}

void AndroidWindow::show() {}

void AndroidWindow::hide() {}

void AndroidWindow::maximize() {}

void AndroidWindow::move(const Point& pos) {}

void AndroidWindow::resize(const Size& size) {}

void AndroidWindow::showMouse() {}

void AndroidWindow::hideMouse() {}

int AndroidWindow::internalLoadMouseCursor(const ImagePtr& image, const Point& hotSpot) { return 0; }

void AndroidWindow::setMouseCursor(int cursorId) {}

void AndroidWindow::restoreMouseCursor() {}

void AndroidWindow::setTitle(const std::string_view title) {}

void AndroidWindow::setMinimumSize(const Size& minimumSize) {}

void AndroidWindow::setFullscreen(bool fullscreen) {}

void AndroidWindow::setIcon(const std::string& iconFile) {}

/* Android specific thngs */
void AndroidWindow::initializeAndroidApp(android_app* app) {
    m_app = app;
    m_app->userData = this;
    m_app->onAppCmd = [](struct android_app * app, int32_t cmd) {
        auto *engine = (AndroidWindow*) app->userData;
        engine->handleCmd(cmd);
    };

    android_app_set_key_event_filter(m_app, NULL);
    android_app_set_motion_event_filter(m_app, NULL);
}

void AndroidWindow::onDisplayDensityChanged(float newDensity) {
    m_baseDisplayDensity = newDensity;
    m_hasBaseDisplayDensity = true;
}

void AndroidWindow::onNativeTouch(int actionType,
                                  uint32_t pointerIndex,
                                  GameActivityMotionEvent* motionEvent) {
    float x = GameActivityPointerAxes_getX(&motionEvent->pointers[pointerIndex]);
    float y = GameActivityPointerAxes_getY(&motionEvent->pointers[pointerIndex]);

    // screen position -> position in the unmagnified frame
    const float zoom = m_touchZoom;
    x = x / zoom + m_touchZoomX * m_size.width();
    y = y / zoom + m_touchZoomY * m_size.height();

    EventType type = NativeEvent::getEventTypeFromInt(actionType);

    m_events.push(NativeEvent(type, x, y));
}

void AndroidWindow::onNativeKeyDown( int keyCode ) {
    KeyCode key = NativeEvent::getKeyCodeFromInt(keyCode);

    m_events.push(NativeEvent(KEY_DOWN, key));
}

void AndroidWindow::onNativeKeyUp( int keyCode ) {
    KeyCode key = NativeEvent::getKeyCodeFromInt(keyCode);

    m_events.push(NativeEvent(KEY_UP, key));
}

void AndroidWindow::nativeCommitText(jstring jString) {
    std::string text = g_androidManager.getStringFromJString(jString);
    m_events.push(NativeEvent(TEXTINPUT, text));
}

void AndroidWindow::handleNativeEvents() {
    int events;
    struct android_poll_source* source;

    // If not visible, block until we get an event; if visible, don't block.
    while ((ALooper_pollOnce(m_visible ? 0 : -1, nullptr, &events, (void**)&source)) >= 0) {
        if (source != nullptr) {
            source->process(m_app, source);
        }

        if (m_app->destroyRequested) {
            internalDestroySurface();
            return;
        }
    }

    processNativeInputEvents();
}

void AndroidWindow::handleCmd(int32_t cmd) {
    ALOGD("handleCmd: cmd=%d", cmd);
    switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            if (m_app->window != nullptr) {
                ALOGD("INIT_WINDOW: window=%p, hasContext=%d", m_app->window, m_eglContext != EGL_NO_CONTEXT);
                if (m_eglContext) {
                    internalCreateGLSurface();
                    internalConnectSurface();
                } else {
                    internalInitGL();
                }
                updateDisplayDensityFromSystem(g_androidManager.getScreenDensity());
                queryGlSize();
                ALOGD("INIT_WINDOW: size=%dx%d, density=%.2f, visible=true", m_size.width(), m_size.height(), m_displayDensity);
                m_visible = true;
            } else {
                ALOGD("INIT_WINDOW: window is null, visible=false");
                m_visible = false;
            }
            break;
        case APP_CMD_LOW_MEMORY:
            ALOGD("LOW_MEMORY: ignoring surface destruction to keep rendering alive");
            // Do NOT destroy the surface on low memory - it prevents recovery
            // since APP_CMD_INIT_WINDOW won't be sent again.
            break;
        case APP_CMD_TERM_WINDOW:
            ALOGD("TERM_WINDOW: setting visible=false");
            m_visible = false;
            internalDestroySurface();
            break;
        case APP_CMD_WINDOW_RESIZED:
        case APP_CMD_CONFIG_CHANGED:
            updateDisplayDensityFromSystem(g_androidManager.getScreenDensity());
            queryGlSize();
            ALOGD("RESIZED/CONFIG_CHANGED: size=%dx%d, density=%.2f", m_size.width(), m_size.height(), m_displayDensity);
            break;
        default:
            break;
    }
}

void AndroidWindow::updateDisplayDensityFromSystem(float screenDensity) {
    if (screenDensity <= 0.f) {
        m_displayDensity = m_baseDisplayDensity;
        return;
    }

    if (!m_hasBaseDisplayDensity) {
        m_baseDisplayDensity = screenDensity;
        m_hasBaseDisplayDensity = true;
        m_displayDensity = screenDensity;
        return;
    }

    if (m_baseDisplayDensity <= 0.f) {
        m_displayDensity = screenDensity;
        return;
    }

    const float ratio = screenDensity / m_baseDisplayDensity;
    if (ratio > 0.9f && ratio < 1.1f) {
        m_displayDensity = screenDensity;
    } else {
        m_displayDensity = m_baseDisplayDensity;
    }
}

void AndroidWindow::beginPinch(GameActivityMotionEvent* motionEvent) {
    const auto& a = motionEvent->pointers[0];
    const auto& b = motionEvent->pointers[1];
    const float ax = GameActivityPointerAxes_getX(&a), ay = GameActivityPointerAxes_getY(&a);
    const float bx = GameActivityPointerAxes_getX(&b), by = GameActivityPointerAxes_getY(&b);

    m_pinchState = PinchState::ACTIVE;
    m_pinchStartDistance = std::max(1.f, std::hypot(ax - bx, ay - by));
    m_pinchStartZoom = m_touchZoom;

    // point of the frame under the fingers; it stays under them during the whole gesture
    const float width = std::max(1, m_size.width()), height = std::max(1, m_size.height());
    m_pinchAnchorX = m_touchZoomX + (ax + bx) / 2.f / width / m_pinchStartZoom;
    m_pinchAnchorY = m_touchZoomY + (ay + by) / 2.f / height / m_pinchStartZoom;
}

void AndroidWindow::updatePinch(GameActivityMotionEvent* motionEvent) {
    const auto& a = motionEvent->pointers[0];
    const auto& b = motionEvent->pointers[1];
    const float ax = GameActivityPointerAxes_getX(&a), ay = GameActivityPointerAxes_getY(&a);
    const float bx = GameActivityPointerAxes_getX(&b), by = GameActivityPointerAxes_getY(&b);

    float zoom = m_pinchStartZoom * std::hypot(ax - bx, ay - by) / m_pinchStartDistance;
    zoom = zoom < 1.08f ? 1.f : std::min(zoom, MAX_TOUCH_ZOOM); // easy to get back to the normal size

    const float width = std::max(1, m_size.width()), height = std::max(1, m_size.height());
    setTouchZoom(zoom, m_pinchAnchorX - (ax + bx) / 2.f / width / zoom,
                 m_pinchAnchorY - (ay + by) / 2.f / height / zoom);
}

// Releases the pressed widget outside of the screen, so nothing is clicked or dropped.
void AndroidWindow::processTouchCancel() {
    m_isDragging = false;
    g_dispatcher.addEvent([this] { m_mouseButtonStates &= ~(1 << Fw::MouseLeftButton); });

    m_inputEvent.reset();
    m_inputEvent.type = Fw::MouseReleaseInputEvent;
    m_inputEvent.mouseButton = Fw::MouseLeftButton;
    m_inputEvent.mouseMoved = Point();
    m_inputEvent.mousePos = Point(-1, -1);

    if (m_onInputEvent)
        m_onInputEvent(m_inputEvent);
}

void AndroidWindow::handleMotionEvent(GameActivityMotionEvent* motionEvent) {
    // a second finger only starts a pinch if it lands right after the first one,
    // otherwise walking with the joystick while touching the screen would zoom
    static constexpr ticks_t PINCH_WINDOW = 500;

    const int actionMasked = motionEvent->action & AMOTION_EVENT_ACTION_MASK;
    const uint32_t actionIndex = (motionEvent->action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK)
            >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;

    const auto press = [&](const uint32_t index) {
        m_primaryPointer = motionEvent->pointers[index].id;
        m_primaryDownTime = stdext::millis();
        onNativeTouch(AMOTION_EVENT_ACTION_DOWN, index, motionEvent);
    };

    const auto cancelPrimary = [&] {
        if (m_primaryPointer == NO_POINTER)
            return;
        m_primaryPointer = NO_POINTER;
        m_events.push(NativeEvent(TOUCH_CANCEL, 0.f, 0.f));
    };

    switch (actionMasked) {
        case AMOTION_EVENT_ACTION_DOWN:
            cancelPrimary();
            m_pinchState = PinchState::NONE;
            press(0);
            break;

        case AMOTION_EVENT_ACTION_POINTER_DOWN:
            if (m_pinchState == PinchState::ACTIVE || motionEvent->pointerCount < 2)
                break;

            if (m_pinchState == PinchState::WAITING_RELEASE) {
                if (motionEvent->pointerCount == 2)
                    beginPinch(motionEvent);
            } else if (m_primaryPointer == NO_POINTER) {
                press(actionIndex);
            } else if (motionEvent->pointerCount == 2 && stdext::millis() - m_primaryDownTime <= PINCH_WINDOW) {
                cancelPrimary();
                beginPinch(motionEvent);
            }
            break;

        case AMOTION_EVENT_ACTION_MOVE:
            if (m_pinchState == PinchState::ACTIVE) {
                if (motionEvent->pointerCount >= 2)
                    updatePinch(motionEvent);
            } else if (m_primaryPointer != NO_POINTER) {
                for (uint32_t i = 0; i < motionEvent->pointerCount; ++i) {
                    if (motionEvent->pointers[i].id == m_primaryPointer) {
                        onNativeTouch(actionMasked, i, motionEvent);
                        break;
                    }
                }
            }
            break;

        case AMOTION_EVENT_ACTION_POINTER_UP:
        case AMOTION_EVENT_ACTION_UP: {
            const uint32_t index = actionMasked == AMOTION_EVENT_ACTION_UP ? 0 : actionIndex;
            if (m_pinchState != PinchState::NONE) {
                m_pinchState = actionMasked == AMOTION_EVENT_ACTION_UP ? PinchState::NONE : PinchState::WAITING_RELEASE;
            } else if (motionEvent->pointers[index].id == m_primaryPointer) {
                m_primaryPointer = NO_POINTER;
                onNativeTouch(AMOTION_EVENT_ACTION_UP, index, motionEvent);
            }
            break;
        }

        case AMOTION_EVENT_ACTION_CANCEL:
            cancelPrimary();
            m_pinchState = PinchState::NONE;
            break;

        default:
            break;
    }
}

void AndroidWindow::processNativeInputEvents() {
    android_input_buffer* inputBuffer = android_app_swap_input_buffers(m_app);

    if (inputBuffer == nullptr) return;

    if (inputBuffer->motionEventsCount != 0) {
        for (uint64_t i = 0; i < inputBuffer->motionEventsCount; ++i) {
            auto* motionEvent = &inputBuffer->motionEvents[i];
            handleMotionEvent(motionEvent);
        }
        android_app_clear_motion_events(inputBuffer);
    }
}

extern "C" {
void Java_com_otclient_NativeInputConnection_nativeCommitText(
        JNIEnv* env, jobject obj, jstring text) {
    ((AndroidWindow&) g_window).nativeCommitText(text);
}

void Java_com_otclient_FakeEditText_onNativeKeyDown(
        JNIEnv* env, jobject obj, jint keyCode ) {
    ((AndroidWindow&) g_window).onNativeKeyDown(keyCode);
}

void Java_com_otclient_FakeEditText_onNativeKeyUp(
        JNIEnv* env, jobject obj, jint keyCode ) {
    ((AndroidWindow&) g_window).onNativeKeyUp(keyCode);
}
}

#endif // ANDROID
