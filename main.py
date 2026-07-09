import sensor
import image
import guider
import time
import os
import tf

# ===================== 照片存储路径 =====================
PHOTO_PATH = "/photos"

def get_next_index():
    try:
        files = os.listdir(PHOTO_PATH)
        max_idx = 0
        for f in files:
            if f.endswith(".jpg"):
                try:
                    num = int(f.replace(".jpg", ""))
                    if num > max_idx:
                        max_idx = num
                except:
                    pass
        return max_idx + 1
    except:
        return 1

def save_photo(img):
    try:
        try:
            os.mkdir(PHOTO_PATH)
        except OSError:
            pass
        idx = get_next_index()
        save_path = "/photos/%d.jpg" % idx
        img.save(save_path)
        print("Photo saved:", save_path)
        return True
    except Exception as e:
        print("Save photo failed:", e)
        return False

# ===================== 辅助函数：设置标签颜色 =====================
def set_label_color(text):
    """根据文本内容设置 guider_ui.screen_label_1 的颜色"""
    try:
        label = guider.ui.screen_label_1
        if text in ("ZDL", "EYE OPEN", "DOOR OPENING!"):
            color = 0x00FF00  # 绿色
        elif text in ("QT", "EYE CLOSED"):
            color = 0xFF0000  # 红色
        else:
            color = 0xFFFFFF  # 白色（默认）
        label.set_style_text_color(color, 0)
    except Exception:
        pass

# ===================== 摄像头配置 =====================
sensor.reset()
sensor.set_pixformat(sensor.RGB565)
sensor.set_framesize(sensor.QVGA)
sensor.set_vflip(True)
sensor.set_hmirror(True)
ROI = (80, 60, 160, 120)
sensor.set_auto_gain(True, gain_db=20, region_of_interest=ROI)
sensor.set_auto_exposure(True, exposure_us=80000, region_of_interest=ROI)
sensor.skip_frames(time=2000)

print("Loading model...")
net = tf.load("trained.tflite", load_to_fb=True)
labels = [line.rstrip('\n') for line in open("labels.txt")]
print("Labels:", labels)

face_cascade = image.HaarCascade("frontalface", stages=25)

# ===================== 眨眼检测参数 =====================
EYE_Y_START = 0.38
EYE_Y_END = 0.48
BLINK_THRESHOLD = 1.13
MIN_BLINKS_REQUIRED = 1

STATE_DETECTING = 0
STATE_VERIFIED = 1

state = STATE_DETECTING
frame_counter = 0
blink_count = 0
currently_closed = False

face_confirmed = False
last_infer_time = 0
INFER_INTERVAL = 500

last_photo_time = 0
PHOTO_INTERVAL = 1000

# ===================== 主循环 =====================
while True:
    img = sensor.snapshot()
    faces = img.find_features(face_cascade, threshold=0.75, scale=1.1)

    if faces and state == STATE_DETECTING:
        face = faces[0]
        x, y, w, h = face
        img.draw_rectangle(x, y, w, h, color=(0,255,0), thickness=2)

        if time.ticks_ms() - last_photo_time > PHOTO_INTERVAL:
            save_photo(img)
            last_photo_time = time.ticks_ms()

        if time.ticks_ms() - last_infer_time > INFER_INTERVAL:
            last_infer_time = time.ticks_ms()
            face_confirmed = False   # 先重置
            try:
                for obj in net.classify(img, min_scale=0.5, scale_mul=0.25):
                    raw_output = obj.output()
                    qt_conf = raw_output[0]
                    zdl_conf = raw_output[1]
                    print("QT: {:.2f}%, ZDL: {:.2f}%".format(qt_conf * 100, zdl_conf * 100))
                    if zdl_conf > 0.8 and zdl_conf > qt_conf:
                        face_confirmed = True
                        guider.lv_result_show("ZDL")
                        set_label_color("ZDL")
                    else:
                        face_confirmed = False   # 【关键修复】识别为 QT 时重置
                        guider.lv_result_show("QT")
                        set_label_color("QT")
            except Exception as e:
                print("Inference error:", e)
                face_confirmed = False  # 异常也重置

        if face_confirmed:
            # 眨眼检测
            eye_y = y + int(h * EYE_Y_START)
            eye_h = int(h * (EYE_Y_END - EYE_Y_START))
            eye_x = x + int(w * 0.2)
            eye_w = int(w * 0.6)
            eye_stats = img.get_statistics(roi=(eye_x, eye_y, eye_w, eye_h))
            face_stats = img.get_statistics(roi=(x, y, w, h))
            if face_stats.mean() > 0:
                ratio = eye_stats.mean() / face_stats.mean()
                is_closed = ratio > BLINK_THRESHOLD
                if currently_closed and not is_closed:
                    blink_count += 1
                    print("Blink detected:", blink_count)
                currently_closed = is_closed
                frame_counter += 1
                if is_closed:
                    guider.lv_result_show("EYE CLOSED")
                    set_label_color("EYE CLOSED")
                else:
                    guider.lv_result_show("EYE OPEN")
                    set_label_color("EYE OPEN")
                if blink_count >= MIN_BLINKS_REQUIRED:
                    guider.lv_result_show("DOOR OPENING!")
                    set_label_color("DOOR OPENING!")
                    save_photo(img)
                    state = STATE_VERIFIED
                    time.sleep_ms(2000)
                    state = STATE_DETECTING
                    blink_count = 0
                    face_confirmed = False
                    guider.lv_result_show("")
                    set_label_color("")

        guider.lv_canvas_show(img)

    else:
        if state != STATE_DETECTING:
            time.sleep_ms(2000)
            state = STATE_DETECTING
            frame_counter = 0
            blink_count = 0
            face_confirmed = False
            guider.lv_result_show("")
            set_label_color("")

    time.sleep_ms(50)