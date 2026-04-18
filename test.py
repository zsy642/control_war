import serial
import time
import struct
import random

class RCWS_Tester:
    def __init__(self, port, baudrate=115200):
        try:
            self.ser = serial.Serial(port, baudrate, timeout=1)
            print(f"✅ 已连接到端口: {port}")
            time.sleep(2)  # 等待 Arduino 重启完成
        except Exception as e:
            print(f"❌ 连接失败: {e}")
            exit()

    def _calculate_checksum(self, payload):
        """计算异或校验和并返回 2 位大写 HEX"""
        checksum = 0
        for char in payload:
            checksum ^= ord(char)
        return f"{checksum:02X}"

    def send_cmd(self, x, y, f, l, e=0, silent=False):
        """封装并发送指令"""
        # 范围限制
        x = max(10, min(170, x))
        y = max(0, min(30, y))

        payload = f"X{x:03d}Y{y:03d}F{f}L{l}E{e}"
        checksum = self._calculate_checksum(payload)
        full_cmd = f"${payload}*{checksum}\n"

        self.ser.write(full_cmd.encode('utf-8'))

        if not silent:
            print(f"📤 发送指令: {full_cmd.strip()}")

        # 读取返回的 DEBUG 和 OK 信息
        response = self.ser.readline().decode('utf-8', errors='ignore').strip()
        if response and not silent:
            print(f"📥 接收回复: {response}")
        return response

    def test_smooth_path(self, start_x, end_x):
        """测试 1: 长距离平滑追逐路径"""
        print(f"\n🚀 开始测试 TC-5.1: 从 {start_x}度 平滑至 {end_x}度")
        self.send_cmd(start_x, 0, 0, 0)
        time.sleep(1) # 等待稳定

        self.send_cmd(end_x, 0, 0, 0)
        print("👀 请观察 PyCharm 控制台或 Arduino 串口绘图器中的 currentUs 跳变...")

        # 持续监控一段时间的输出数据
        start_time = time.time()
        while time.time() - start_time < 10:
            if self.ser.in_waiting:
                line = self.ser.readline().decode('utf-8', errors='ignore').strip()
                if "DEBUG" in line:
                    print(f"🧵 步进轨迹: {line}")

    def test_emergency_stop(self):
        """测试 2: 中途紧急折返测试 (TC-6.1)"""
        print("\n🚀 开始测试 TC-6.1: 中途紧急折返")
        self.send_cmd(10, 0, 0, 0)
        time.sleep(0.4) # 缩短等待，防止触发看门狗

        print("-> 发起长跨度移动...")
        self.send_cmd(170, 0, 0, 0)
        time.sleep(0.3) # 在移动中途（约 300ms 后）

        print("-> !!! 立即下达反向指令 !!!")
        self.send_cmd(10, 0, 0, 0)

        # 持续读取缓冲区，观察掉头轨迹
        start_time = time.time()
        while time.time() - start_time < 1.5:
            if self.ser.in_waiting:
                print(f"📈 动态日志: {self.ser.readline().decode('utf-8', errors='ignore').strip()}")


    def test_stress_bomb(self, count=100):
        """测试 3: 高频指令轰炸 (TC-4.1)"""
        print(f"\n🚀 开始测试 TC-4.1: 高频压力测试 ({count}次)")
        for i in range(count):
            self.send_cmd(90 + (i % 20), 0, 0, 0, silent=True)
            time.sleep(0.02) # 50Hz 频率
        print(f"✅ 完成 {count} 次高频下发，请检查单片机是否存活并回复了最后一条 OK")

    def test_watchdog(self):
        """测试 4: 看门狗超时复位 (TC-R3)"""
        print("\n🚀 开始测试 TC-R3: 看门狗触发 (等待 0.6s)")
        self.send_cmd(90, 0, 1, 1) # 开启执行器和灯

        # 把刚才的 OK 和 DEBUG 先读掉并清空
        time.sleep(0.1)
        while self.ser.in_waiting:
            self.ser.readline()

        # 死等 0.6s，触发看门狗
        time.sleep(0.6)

        # 现在去读看门狗的报警
        if self.ser.in_waiting:
            response = self.ser.readline().decode('utf-8', errors='ignore').strip()
            print(f"📥 预期复位信息: {response}")

    def test_network_jitter(self):
        print("模拟极端网络抖动...")
        for i in range(50):
            # 模拟：有时候卡顿 200ms，有时候瞬间连发 0ms
            delay = random.choice([0.0, 0.0, 0.2, 0.05])
            time.sleep(delay)
            self.send_cmd(90 + (i%20), 0, 0, 0, silent=True)
# 持续读取缓冲区，观察掉头轨迹
        start_time = time.time()
        while time.time() - start_time < 1.5:
            if self.ser.in_waiting:
                print(f"📈 动态日志: {self.ser.readline().decode('utf-8', errors='ignore').strip()}")# --- 主程序入口 ---
if __name__ == "__main__":
    # 请根据你的设备修改串口号，Windows通常是 'COM3', 'COM4' 等
    tester = RCWS_Tester(port='COM7')

    # 你可以逐个取消注释来运行不同的测试场景
    #tester.test_smooth_path(10, 170)
    #tester.test_emergency_stop()
    tester.test_stress_bomb(50)
    #tester.test_watchdog()
    tester.test_network_jitter()
    #tester.ser.close()