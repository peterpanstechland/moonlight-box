"""
Moonlight Box Test Application
测试上位机 - 用于测试 Receiver HID 设备功能

功能:
1. 监听系统媒体键 (Play/Pause)
2. 显示设备状态
3. 事件日志
4. 模拟测试 - 无需硬件也可以测试软件功能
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
        self.root.geometry("800x550")
        self.root.configure(bg='#1a1a2e')
        
        # State
        self.is_playing = False
        self.key_press_count = 0
        
        self.setup_ui()
        self.setup_keyboard_listener()
        
        self.log_message("系统启动", "应用程序已启动，等待 HID 设备输入...")
        self.log_message("提示", "请将 Receiver 设备插入 USB 端口")
        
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
        box_frame = tk.Frame(status_frame, bg='#16213e', padx=30, pady=20)
        box_frame.pack(side=tk.LEFT, expand=True, fill=tk.BOTH, padx=(0, 10))
        
        tk.Label(box_frame, text="盒子状态", bg='#16213e', fg='#888', font=('Segoe UI', 11)).pack()
        self.box_status_label = tk.Label(box_frame, text="等待信号...", bg='#16213e', fg='#666', 
                                         font=('Segoe UI', 20, 'bold'))
        self.box_status_label.pack(pady=8)
        
        # Play Status  
        play_frame = tk.Frame(status_frame, bg='#16213e', padx=30, pady=20)
        play_frame.pack(side=tk.LEFT, expand=True, fill=tk.BOTH, padx=(10, 0))
        
        tk.Label(play_frame, text="播放状态", bg='#16213e', fg='#888', font=('Segoe UI', 11)).pack()
        self.play_status_label = tk.Label(play_frame, text="⏹ 停止", bg='#16213e', fg='#ff6b6b', 
                                          font=('Segoe UI', 20, 'bold'))
        self.play_status_label.pack(pady=8)
        
        # Key Press Counter
        counter_frame = tk.Frame(status_frame, bg='#16213e', padx=30, pady=20)
        counter_frame.pack(side=tk.LEFT, expand=True, fill=tk.BOTH, padx=(10, 0))
        
        tk.Label(counter_frame, text="按键次数", bg='#16213e', fg='#888', font=('Segoe UI', 11)).pack()
        self.counter_label = tk.Label(counter_frame, text="0", bg='#16213e', fg='#00d4ff', 
                                      font=('Segoe UI', 20, 'bold'))
        self.counter_label.pack(pady=8)
        
        # Control Panel
        control_frame = tk.Frame(main_frame, bg='#1a1a2e')
        control_frame.pack(fill=tk.X, pady=20)
        
        # Manual controls
        self.play_btn = tk.Button(control_frame, text="▶ 播放/暂停", command=self.toggle_play,
                                 bg='#00d4ff', fg='#1a1a2e', font=('Segoe UI', 11, 'bold'),
                                 relief=tk.FLAT, padx=20, pady=8, cursor='hand2')
        self.play_btn.pack(side=tk.LEFT, padx=5)
        
        # Separator
        tk.Frame(control_frame, bg='#333', width=2).pack(side=tk.LEFT, fill=tk.Y, padx=15)
        
        # Simulate buttons for testing without hardware
        tk.Label(control_frame, text="模拟测试:", bg='#1a1a2e', fg='#666', 
                font=('Segoe UI', 10)).pack(side=tk.LEFT, padx=(0, 8))
        
        sim_open_btn = tk.Button(control_frame, text="📤 模拟开盖", 
                                command=lambda: self.simulate_box_event(True),
                                bg='#2d4a22', fg='white', font=('Segoe UI', 10),
                                relief=tk.FLAT, padx=12, pady=5, cursor='hand2')
        sim_open_btn.pack(side=tk.LEFT, padx=3)
        
        sim_close_btn = tk.Button(control_frame, text="📥 模拟关盖", 
                                 command=lambda: self.simulate_box_event(False),
                                 bg='#4a2222', fg='white', font=('Segoe UI', 10),
                                 relief=tk.FLAT, padx=12, pady=5, cursor='hand2')
        sim_close_btn.pack(side=tk.LEFT, padx=3)
        
        # Reset counter
        reset_btn = tk.Button(control_frame, text="🔄 重置计数", 
                             command=self.reset_counter,
                             bg='#333', fg='white', font=('Segoe UI', 10),
                             relief=tk.FLAT, padx=12, pady=5, cursor='hand2')
        reset_btn.pack(side=tk.RIGHT, padx=3)
        
        # Log Panel
        log_frame = tk.Frame(main_frame, bg='#0f0f1a')
        log_frame.pack(fill=tk.BOTH, expand=True, pady=(10, 0))
        
        tk.Label(log_frame, text="📋 事件日志", bg='#0f0f1a', fg='#00d4ff', 
                font=('Segoe UI', 11, 'bold'), anchor='w').pack(fill=tk.X, padx=12, pady=(12, 6))
        
        self.log_text = scrolledtext.ScrolledText(log_frame, height=10, bg='#0a0a15', fg='#00ff88',
                                                   font=('Consolas', 10), relief=tk.FLAT,
                                                   insertbackground='#00ff88')
        self.log_text.pack(fill=tk.BOTH, expand=True, padx=12, pady=(0, 12))
        self.log_text.config(state=tk.DISABLED)
        
        # Footer
        footer = tk.Label(main_frame, 
                         text="按下 Media Play/Pause 键或使用模拟按钮测试  |  Ctrl+Q 退出", 
                         bg='#1a1a2e', fg='#444', font=('Segoe UI', 9))
        footer.pack(pady=(10, 0))
        
        # Keyboard shortcut
        self.root.bind('<Control-q>', lambda e: self.on_closing())
        self.root.protocol("WM_DELETE_WINDOW", self.on_closing)
        
    def setup_keyboard_listener(self):
        """Setup global keyboard listener for media keys"""
        def on_press(key):
            try:
                # Check for media keys
                if key == keyboard.Key.media_play_pause:
                    self.root.after(0, lambda: self.on_media_key("PLAY_PAUSE"))
                elif hasattr(key, 'vk'):
                    # VK_MEDIA_PLAY_PAUSE = 0xB3
                    if key.vk == 0xB3:
                        self.root.after(0, lambda: self.on_media_key("PLAY_PAUSE"))
            except AttributeError:
                pass
                
        self.keyboard_listener = keyboard.Listener(on_press=on_press)
        self.keyboard_listener.start()
        
    def on_media_key(self, key_type):
        """Handle media key press"""
        self.key_press_count += 1
        self.counter_label.config(text=str(self.key_press_count))
        self.log_message("HID 输入", f"检测到媒体键: {key_type} (第 {self.key_press_count} 次)")
        
        if key_type == "PLAY_PAUSE":
            if self.is_playing:
                self.set_box_status(False)
                self.pause_playback()
            else:
                self.set_box_status(True)
                self.start_playback()
                
    def simulate_box_event(self, is_open):
        """Simulate box open/close for testing without hardware"""
        if is_open:
            self.log_message("模拟", "模拟盒子打开 - 磁铁检测到")
            self.set_box_status(True)
            self.start_playback()
        else:
            self.log_message("模拟", "模拟盒子关闭 - 磁铁未检测到")
            self.set_box_status(False)
            self.pause_playback()
            
    def set_box_status(self, is_open):
        """Update box status display"""
        if is_open:
            self.box_status_label.config(text="📭 已打开", fg='#00ff88')
        else:
            self.box_status_label.config(text="📪 已关闭", fg='#ff6b6b')
                
    def start_playback(self):
        """Start playback"""
        if not self.is_playing:
            self.is_playing = True
            self.play_status_label.config(text="▶ 播放中", fg='#00ff88')
            self.log_message("播放", "开始播放")
                    
    def pause_playback(self):
        """Pause playback"""
        if self.is_playing:
            self.is_playing = False
            self.play_status_label.config(text="⏸ 暂停", fg='#ffaa00')
            self.log_message("播放", "已暂停")
                    
    def toggle_play(self):
        """Toggle play/pause state"""
        if self.is_playing:
            self.pause_playback()
            self.set_box_status(False)
        else:
            self.start_playback()
            self.set_box_status(True)
            
    def reset_counter(self):
        """Reset key press counter"""
        self.key_press_count = 0
        self.counter_label.config(text="0")
        self.log_message("系统", "按键计数已重置")
            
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
