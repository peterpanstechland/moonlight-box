"""
Moonlight Box Test Application
测试上位机 - 用于测试 Receiver HID 设备功能

功能:
1. 监听系统媒体键 (Play/Pause/独立Play/独立Pause)
2. 显示设备状态
3. 事件日志
4. 模拟测试 - 无需硬件也可以测试软件功能

更新: 支持独立的 PLAY (0xB0) 和 PAUSE (0xB1) HID 命令
"""

import tkinter as tk
from tkinter import ttk, scrolledtext
import threading
from datetime import datetime
from pynput import keyboard
import subprocess
import sys

class MoonlightBoxTestApp:
    def __init__(self, root):
        self.root = root
        self.root.title("Moonlight Box 测试上位机")
        self.root.geometry("850x600")
        self.root.configure(bg='#1a1a2e')
        
        # State
        self.is_playing = False
        self.key_press_count = 0
        self.play_count = 0
        self.pause_count = 0
        
        self.setup_ui()
        self.setup_keyboard_listener()
        
        self.log_message("系统启动", "应用程序已启动，等待 HID 设备输入...")
        self.log_message("提示", "请将 Receiver 设备插入 USB 端口")
        self.log_message("模式", "支持独立 PLAY/PAUSE 命令 (非 toggle 模式)")
        
    def setup_ui(self):
        # Main container
        main_frame = tk.Frame(self.root, bg='#1a1a2e', padx=20, pady=20)
        main_frame.pack(fill=tk.BOTH, expand=True)
        
        # Title
        title_label = tk.Label(main_frame, text="🌙 Moonlight Box 测试上位机", 
                              bg='#1a1a2e', fg='#00d4ff', font=('Segoe UI', 18, 'bold'))
        title_label.pack(pady=(0, 20))
        
        # Status Panel
        status_frame = tk.Frame(main_frame, bg='#1a1a2e')
        status_frame.pack(fill=tk.X, pady=10)
        
        # Box Status
        box_frame = tk.Frame(status_frame, bg='#16213e', padx=25, pady=15)
        box_frame.pack(side=tk.LEFT, expand=True, fill=tk.BOTH, padx=(0, 5))
        
        tk.Label(box_frame, text="盒子状态", bg='#16213e', fg='#888', font=('Segoe UI', 10)).pack()
        self.box_status_label = tk.Label(box_frame, text="等待信号...", bg='#16213e', fg='#666', 
                                         font=('Segoe UI', 18, 'bold'))
        self.box_status_label.pack(pady=5)
        
        # Play Status  
        play_frame = tk.Frame(status_frame, bg='#16213e', padx=25, pady=15)
        play_frame.pack(side=tk.LEFT, expand=True, fill=tk.BOTH, padx=5)
        
        tk.Label(play_frame, text="播放状态", bg='#16213e', fg='#888', font=('Segoe UI', 10)).pack()
        self.play_status_label = tk.Label(play_frame, text="⏹ 停止", bg='#16213e', fg='#ff6b6b', 
                                          font=('Segoe UI', 18, 'bold'))
        self.play_status_label.pack(pady=5)
        
        # Play Counter
        play_counter_frame = tk.Frame(status_frame, bg='#16213e', padx=25, pady=15)
        play_counter_frame.pack(side=tk.LEFT, expand=True, fill=tk.BOTH, padx=5)
        
        tk.Label(play_counter_frame, text="播放次数", bg='#16213e', fg='#888', font=('Segoe UI', 10)).pack()
        self.play_counter_label = tk.Label(play_counter_frame, text="0", bg='#16213e', fg='#00ff88', 
                                          font=('Segoe UI', 18, 'bold'))
        self.play_counter_label.pack(pady=5)
        
        # Pause Counter
        pause_counter_frame = tk.Frame(status_frame, bg='#16213e', padx=25, pady=15)
        pause_counter_frame.pack(side=tk.LEFT, expand=True, fill=tk.BOTH, padx=(5, 0))
        
        tk.Label(pause_counter_frame, text="暂停次数", bg='#16213e', fg='#888', font=('Segoe UI', 10)).pack()
        self.pause_counter_label = tk.Label(pause_counter_frame, text="0", bg='#16213e', fg='#ffaa00', 
                                           font=('Segoe UI', 18, 'bold'))
        self.pause_counter_label.pack(pady=5)
        
        # Control Panel
        control_frame = tk.Frame(main_frame, bg='#1a1a2e')
        control_frame.pack(fill=tk.X, pady=15)
        
        # Simulate buttons for testing without hardware
        tk.Label(control_frame, text="模拟 HID 命令:", bg='#1a1a2e', fg='#666', 
                font=('Segoe UI', 10)).pack(side=tk.LEFT, padx=(0, 8))
        
        sim_play_btn = tk.Button(control_frame, text="▶ PLAY (0xB0)", 
                                command=lambda: self.on_hid_command("PLAY"),
                                bg='#2d4a22', fg='white', font=('Segoe UI', 10, 'bold'),
                                relief=tk.FLAT, padx=15, pady=6, cursor='hand2')
        sim_play_btn.pack(side=tk.LEFT, padx=3)
        
        sim_pause_btn = tk.Button(control_frame, text="⏸ PAUSE (0xB1)", 
                                 command=lambda: self.on_hid_command("PAUSE"),
                                 bg='#4a2222', fg='white', font=('Segoe UI', 10, 'bold'),
                                 relief=tk.FLAT, padx=15, pady=6, cursor='hand2')
        sim_pause_btn.pack(side=tk.LEFT, padx=3)
        
        sim_toggle_btn = tk.Button(control_frame, text="⏯ TOGGLE (0xCD)", 
                                  command=lambda: self.on_hid_command("TOGGLE"),
                                  bg='#3a3a5a', fg='white', font=('Segoe UI', 10),
                                  relief=tk.FLAT, padx=12, pady=6, cursor='hand2')
        sim_toggle_btn.pack(side=tk.LEFT, padx=3)
        
        # Reset counter
        reset_btn = tk.Button(control_frame, text="🔄 重置", 
                             command=self.reset_counter,
                             bg='#333', fg='white', font=('Segoe UI', 10),
                             relief=tk.FLAT, padx=12, pady=6, cursor='hand2')
        reset_btn.pack(side=tk.RIGHT, padx=3)
        
        # Log Panel
        log_frame = tk.Frame(main_frame, bg='#0f0f1a')
        log_frame.pack(fill=tk.BOTH, expand=True, pady=(10, 0))
        
        tk.Label(log_frame, text="📋 事件日志 (显示所有按键以便调试)", bg='#0f0f1a', fg='#00d4ff', 
                font=('Segoe UI', 11, 'bold'), anchor='w').pack(fill=tk.X, padx=12, pady=(12, 6))
        
        self.log_text = scrolledtext.ScrolledText(log_frame, height=12, bg='#0a0a15', fg='#00ff88',
                                                   font=('Consolas', 9), relief=tk.FLAT,
                                                   insertbackground='#00ff88')
        self.log_text.pack(fill=tk.BOTH, expand=True, padx=12, pady=(0, 12))
        self.log_text.config(state=tk.DISABLED)
        
        # Footer
        footer = tk.Label(main_frame, 
                         text="PLAY=开盒播放 | PAUSE=关盒暂停 | 所有按键事件会被记录  |  Ctrl+Q 退出", 
                         bg='#1a1a2e', fg='#444', font=('Segoe UI', 9))
        footer.pack(pady=(10, 0))
        
        # Keyboard shortcut
        self.root.bind('<Control-q>', lambda e: self.on_closing())
        self.root.protocol("WM_DELETE_WINDOW", self.on_closing)
        
    def setup_keyboard_listener(self):
        """Setup global keyboard listener for media keys"""
        def on_press(key):
            try:
                key_name = str(key)
                vk_code = getattr(key, 'vk', None)
                
                # 检查 pynput 特殊媒体键
                if key == keyboard.Key.media_play_pause:
                    self.root.after(0, lambda: self.on_hid_command("TOGGLE"))
                    return
                
                # 尝试检测独立的 play/pause 键 (某些系统支持)
                if hasattr(keyboard.Key, 'media_play') and key == keyboard.Key.media_play:
                    self.root.after(0, lambda: self.on_hid_command("PLAY"))
                    return
                if hasattr(keyboard.Key, 'media_pause') and key == keyboard.Key.media_pause:
                    self.root.after(0, lambda: self.on_hid_command("PAUSE"))
                    return
                
                # 通过 VK 代码检测
                if vk_code is not None:
                    # Windows 媒体键 VK 代码
                    # VK_MEDIA_NEXT_TRACK = 0xB0 (176)
                    # VK_MEDIA_PREV_TRACK = 0xB1 (177)
                    # VK_MEDIA_STOP = 0xB2 (178)
                    # VK_MEDIA_PLAY_PAUSE = 0xB3 (179)
                    
                    if vk_code == 0xB3 or vk_code == 179:
                        self.root.after(0, lambda: self.on_hid_command("TOGGLE"))
                    elif vk_code == 0xB2 or vk_code == 178:
                        # STOP 键 - 当作 PAUSE 处理
                        self.root.after(0, lambda: self.on_hid_command("PAUSE"))
                    elif vk_code >= 0xB0 and vk_code <= 0xB7:
                        # 其他媒体键 - 记录
                        self.root.after(0, lambda k=key_name, v=vk_code: 
                            self.log_message("媒体键", f"{k} (VK=0x{v:02X})"))
                    
                    # 记录所有带 VK 代码的按键
                    self.root.after(0, lambda k=key_name, v=vk_code: 
                        self.log_message("按键", f"{k} VK=0x{v:02X} ({v})"))
                        
            except Exception as e:
                self.root.after(0, lambda err=str(e): 
                    self.log_message("错误", f"按键处理异常: {err}"))
                
        self.keyboard_listener = keyboard.Listener(on_press=on_press)
        self.keyboard_listener.start()
        
    def on_hid_command(self, cmd_type):
        """Handle HID command - PLAY, PAUSE, or TOGGLE"""
        self.key_press_count += 1
        
        if cmd_type == "PLAY":
            self.play_count += 1
            self.play_counter_label.config(text=str(self.play_count))
            self.log_message("HID", f"收到 PLAY 命令 (开盒=播放)")
            self.set_box_status(True)
            self.start_playback()
            
        elif cmd_type == "PAUSE":
            self.pause_count += 1
            self.pause_counter_label.config(text=str(self.pause_count))
            self.log_message("HID", f"收到 PAUSE 命令 (关盒=暂停)")
            self.set_box_status(False)
            self.pause_playback()
            
        elif cmd_type == "TOGGLE":
            self.log_message("HID", f"收到 TOGGLE 命令 (切换状态)")
            if self.is_playing:
                self.pause_count += 1
                self.pause_counter_label.config(text=str(self.pause_count))
                self.set_box_status(False)
                self.pause_playback()
            else:
                self.play_count += 1
                self.play_counter_label.config(text=str(self.play_count))
                self.set_box_status(True)
                self.start_playback()
            
    def set_box_status(self, is_open):
        """Update box status display"""
        if is_open:
            self.box_status_label.config(text="📭 已打开", fg='#00ff88')
        else:
            self.box_status_label.config(text="📪 已关闭", fg='#ff6b6b')
                
    def start_playback(self):
        """Start playback"""
        self.is_playing = True
        self.play_status_label.config(text="▶ 播放中", fg='#00ff88')
        self.log_message("播放", "▶ 开始播放")
                    
    def pause_playback(self):
        """Pause playback"""
        self.is_playing = False
        self.play_status_label.config(text="⏸ 暂停", fg='#ffaa00')
        self.log_message("播放", "⏸ 已暂停")
            
    def reset_counter(self):
        """Reset all counters"""
        self.key_press_count = 0
        self.play_count = 0
        self.pause_count = 0
        self.play_counter_label.config(text="0")
        self.pause_counter_label.config(text="0")
        self.log_message("系统", "计数已重置")
            
    def log_message(self, category, message):
        """Add message to log"""
        timestamp = datetime.now().strftime("%H:%M:%S.%f")[:-3]
        log_entry = f"[{timestamp}] [{category}] {message}\n"
        
        self.log_text.config(state=tk.NORMAL)
        self.log_text.insert(tk.END, log_entry)
        self.log_text.see(tk.END)
        self.log_text.config(state=tk.DISABLED)
        
    def on_closing(self):
        """Cleanup on exit"""
        self.keyboard_listener.stop()
        self.root.destroy()


def main():
    root = tk.Tk()
    app = MoonlightBoxTestApp(root)
    root.mainloop()


if __name__ == "__main__":
    main()
