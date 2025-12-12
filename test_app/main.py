"""
Moonlight Box Test Application
测试上位机 - 用于测试 Receiver HID 设备功能

功能:
1. 监听系统媒体键 (Play/Pause)
2. 播放测试视频，响应媒体键控制
3. 显示设备状态日志
"""

import tkinter as tk
from tkinter import ttk, filedialog, scrolledtext
import threading
import time
from datetime import datetime
from pynput import keyboard
import pygame
import os
import sys

class MoonlightBoxTestApp:
    def __init__(self, root):
        self.root = root
        self.root.title("Moonlight Box 测试上位机")
        self.root.geometry("800x600")
        self.root.configure(bg='#1a1a2e')
        
        # State
        self.is_playing = False
        self.video_loaded = False
        self.video_path = None
        
        # Initialize pygame for video/audio
        pygame.init()
        pygame.mixer.init()
        
        self.setup_ui()
        self.setup_keyboard_listener()
        
        self.log_message("系统启动", "应用程序已启动，等待 HID 设备输入...")
        self.log_message("提示", "请将 Receiver 设备插入 USB 端口")
        
    def setup_ui(self):
        # Style
        style = ttk.Style()
        style.theme_use('clam')
        style.configure('TFrame', background='#1a1a2e')
        style.configure('TLabel', background='#1a1a2e', foreground='#eaeaea', font=('Segoe UI', 10))
        style.configure('Title.TLabel', font=('Segoe UI', 16, 'bold'), foreground='#00d4ff')
        style.configure('Status.TLabel', font=('Segoe UI', 24, 'bold'))
        style.configure('TButton', font=('Segoe UI', 10), padding=10)
        
        # Main container
        main_frame = ttk.Frame(self.root, padding=20)
        main_frame.pack(fill=tk.BOTH, expand=True)
        
        # Title
        title_label = ttk.Label(main_frame, text="🌙 Moonlight Box 测试上位机", style='Title.TLabel')
        title_label.pack(pady=(0, 20))
        
        # Status Panel
        status_frame = ttk.Frame(main_frame)
        status_frame.pack(fill=tk.X, pady=10)
        
        # Box Status
        box_frame = tk.Frame(status_frame, bg='#16213e', padx=20, pady=15)
        box_frame.pack(side=tk.LEFT, expand=True, fill=tk.BOTH, padx=(0, 10))
        
        tk.Label(box_frame, text="盒子状态", bg='#16213e', fg='#888', font=('Segoe UI', 10)).pack()
        self.box_status_label = tk.Label(box_frame, text="等待信号...", bg='#16213e', fg='#666', font=('Segoe UI', 18, 'bold'))
        self.box_status_label.pack(pady=5)
        
        # Play Status  
        play_frame = tk.Frame(status_frame, bg='#16213e', padx=20, pady=15)
        play_frame.pack(side=tk.LEFT, expand=True, fill=tk.BOTH, padx=(10, 0))
        
        tk.Label(play_frame, text="播放状态", bg='#16213e', fg='#888', font=('Segoe UI', 10)).pack()
        self.play_status_label = tk.Label(play_frame, text="⏹ 停止", bg='#16213e', fg='#ff6b6b', font=('Segoe UI', 18, 'bold'))
        self.play_status_label.pack(pady=5)
        
        # Control Panel
        control_frame = ttk.Frame(main_frame)
        control_frame.pack(fill=tk.X, pady=20)
        
        # Video file selection
        self.video_label = tk.Label(control_frame, text="未选择视频文件", bg='#1a1a2e', fg='#888', font=('Segoe UI', 9))
        self.video_label.pack(side=tk.LEFT, padx=(0, 10))
        
        select_btn = tk.Button(control_frame, text="📁 选择视频", command=self.select_video,
                              bg='#0f3460', fg='white', font=('Segoe UI', 10), 
                              relief=tk.FLAT, padx=15, pady=5, cursor='hand2')
        select_btn.pack(side=tk.LEFT, padx=5)
        
        # Manual controls
        self.play_btn = tk.Button(control_frame, text="▶ 播放", command=self.toggle_play,
                                 bg='#00d4ff', fg='#1a1a2e', font=('Segoe UI', 10, 'bold'),
                                 relief=tk.FLAT, padx=15, pady=5, cursor='hand2')
        self.play_btn.pack(side=tk.LEFT, padx=5)
        
        # Simulate buttons for testing without hardware
        ttk.Separator(control_frame, orient='vertical').pack(side=tk.LEFT, fill=tk.Y, padx=15)
        
        tk.Label(control_frame, text="模拟测试:", bg='#1a1a2e', fg='#666', font=('Segoe UI', 9)).pack(side=tk.LEFT, padx=(0, 5))
        
        sim_open_btn = tk.Button(control_frame, text="📤 模拟开盖", command=lambda: self.simulate_box_event(True),
                                bg='#2d4a22', fg='white', font=('Segoe UI', 9),
                                relief=tk.FLAT, padx=10, pady=3, cursor='hand2')
        sim_open_btn.pack(side=tk.LEFT, padx=2)
        
        sim_close_btn = tk.Button(control_frame, text="📥 模拟关盖", command=lambda: self.simulate_box_event(False),
                                 bg='#4a2222', fg='white', font=('Segoe UI', 9),
                                 relief=tk.FLAT, padx=10, pady=3, cursor='hand2')
        sim_close_btn.pack(side=tk.LEFT, padx=2)
        
        # Log Panel
        log_frame = tk.Frame(main_frame, bg='#0f0f1a')
        log_frame.pack(fill=tk.BOTH, expand=True, pady=(10, 0))
        
        tk.Label(log_frame, text="📋 事件日志", bg='#0f0f1a', fg='#00d4ff', 
                font=('Segoe UI', 10, 'bold'), anchor='w').pack(fill=tk.X, padx=10, pady=(10, 5))
        
        self.log_text = scrolledtext.ScrolledText(log_frame, height=12, bg='#0a0a15', fg='#00ff88',
                                                   font=('Consolas', 9), relief=tk.FLAT,
                                                   insertbackground='#00ff88')
        self.log_text.pack(fill=tk.BOTH, expand=True, padx=10, pady=(0, 10))
        self.log_text.config(state=tk.DISABLED)
        
        # Footer
        footer = tk.Label(main_frame, text="按 Media Play/Pause 键或使用模拟按钮测试 | Ctrl+Q 退出", 
                         bg='#1a1a2e', fg='#444', font=('Segoe UI', 8))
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
                    # Some systems use virtual key codes
                    # VK_MEDIA_PLAY_PAUSE = 0xB3
                    if key.vk == 0xB3:
                        self.root.after(0, lambda: self.on_media_key("PLAY_PAUSE"))
            except AttributeError:
                pass
                
        self.keyboard_listener = keyboard.Listener(on_press=on_press)
        self.keyboard_listener.start()
        
    def on_media_key(self, key_type):
        """Handle media key press"""
        self.log_message("HID 输入", f"检测到媒体键: {key_type}")
        
        if key_type == "PLAY_PAUSE":
            if self.is_playing:
                self.set_box_status(False)
                self.pause_video()
            else:
                self.set_box_status(True)
                self.play_video()
                
    def simulate_box_event(self, is_open):
        """Simulate box open/close for testing without hardware"""
        if is_open:
            self.log_message("模拟", "模拟盒子打开 - 磁铁检测到")
            self.set_box_status(True)
            self.play_video()
        else:
            self.log_message("模拟", "模拟盒子关闭 - 磁铁未检测到")
            self.set_box_status(False)
            self.pause_video()
            
    def set_box_status(self, is_open):
        """Update box status display"""
        if is_open:
            self.box_status_label.config(text="📭 已打开", fg='#00ff88')
        else:
            self.box_status_label.config(text="📪 已关闭", fg='#ff6b6b')
            
    def select_video(self):
        """Open file dialog to select video"""
        filetypes = [
            ("视频文件", "*.mp4 *.avi *.mkv *.mov *.wmv"),
            ("MP3 音频", "*.mp3 *.wav *.ogg"),
            ("所有文件", "*.*")
        ]
        filepath = filedialog.askopenfilename(title="选择测试媒体文件", filetypes=filetypes)
        if filepath:
            self.video_path = filepath
            filename = os.path.basename(filepath)
            self.video_label.config(text=f"📹 {filename}")
            self.video_loaded = True
            self.log_message("媒体", f"已加载: {filename}")
            
            # Try to load as audio for simple playback test
            try:
                pygame.mixer.music.load(filepath)
                self.log_message("媒体", "音频已准备就绪")
            except Exception as e:
                self.log_message("警告", f"无法加载为音频: {e}")
                self.log_message("提示", "可以使用系统媒体播放器配合测试")
                
    def play_video(self):
        """Start/resume playback"""
        if not self.is_playing:
            self.is_playing = True
            self.play_status_label.config(text="▶ 播放中", fg='#00ff88')
            self.play_btn.config(text="⏸ 暂停")
            self.log_message("播放", "开始播放")
            
            if self.video_loaded:
                try:
                    pygame.mixer.music.play()
                except:
                    pass
                    
    def pause_video(self):
        """Pause playback"""
        if self.is_playing:
            self.is_playing = False
            self.play_status_label.config(text="⏸ 暂停", fg='#ffaa00')
            self.play_btn.config(text="▶ 播放")
            self.log_message("播放", "已暂停")
            
            if self.video_loaded:
                try:
                    pygame.mixer.music.pause()
                except:
                    pass
                    
    def toggle_play(self):
        """Toggle play/pause state"""
        if self.is_playing:
            self.pause_video()
            self.set_box_status(False)
        else:
            self.play_video()
            self.set_box_status(True)
            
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
        pygame.quit()
        self.root.destroy()


def main():
    root = tk.Tk()
    app = MoonlightBoxTestApp(root)
    root.mainloop()


if __name__ == "__main__":
    main()

