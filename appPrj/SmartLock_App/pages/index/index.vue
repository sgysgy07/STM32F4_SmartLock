<template>
	<view class="container" :class="{'dark-mode': isDarkMode}">
		<view class="status-bar">
			<text class="title">{{ currentDeviceName || '请选择设备' }}</text>
			<view class="status-right">
				<view class="theme-switch" @click="toggleTheme">
					<text class="theme-icon">{{ isDarkMode ? '🌙 深色' : '☀️ 浅色' }}</text>
				</view>
				<view class="status-indicator">
					<view class="dot" :class="{ 'online': isConnected }"></view>
					<text class="status-text">{{ isConnected ? '设备在线' : '设备离线' }}</text>
				</view>
			</view>
		</view>

		<view class="unlock-btn-wrapper">
			<button class="unlock-btn" 
					:class="{ 
						'disabled': (!isConnected || isUnlocking) && !isLockedOut && !isSafeMode, 
						'locked': isLockedOut, 
						'safe': isSafeMode && !isLockedOut 
					}" 
					@click="sendUnlockCmd">
				<text class="btn-icon">{{ isLockedOut ? '🚫' : (isSafeMode ? '🛡️' : (isUnlocking ? '⏳' : '🔓')) }}</text>
				<text class="btn-text">{{ isLockedOut ? '系统锁定中' : (isSafeMode ? '安全模式' : (isUnlocking ? '运转中...' : '一键开锁')) }}</text>
			</button>
		</view>

		<view class="log-box">
			<text class="log-title">操作动态</text>
			<text class="log-content">{{ latestLog }}</text>
		</view>

		<view class="action-group">
			<button class="action-btn" @click="goToUsers">⚙️ 设备管理</button>
			<button class="action-btn" @click="goToHistory">📅 历史记录</button>
		</view>

		<view class="alarm-overlay" v-if="showAlarm">
			<view class="alarm-box">
				<text class="alarm-icon">🚨</text>
				<text class="alarm-title">安全警告</text>
				<text class="alarm-desc">门锁多次开锁失败，注意人身财产安全！</text>
				<view class="alarm-time-badge" v-if="lockoutTimeText">
					🔐 锁定解除时间: {{ lockoutTimeText }}
				</view>
				<button class="alarm-btn" @click="closeAlarm">确认</button>
			</view>
		</view>
	</view>
</template>

<script setup>
import { ref } from 'vue';
import { onShow, onHide } from '@dcloudio/uni-app';

const db = uniCloud.database();
const BEMFA_UID = "2fb583802c5c4dcabd9db2f6e48ea6a2"; 
const BEMFA_TYPE = "1"; 

const currentTopic = ref("");
const currentDeviceName = ref("");

const isConnected = ref(uni.getStorageSync('globalOnlineStatus') || false); 
const isDarkMode = ref(uni.getStorageSync('themeMode') === 'dark'); 

const isUnlocking = ref(false); 
const latestLog = ref("暂无操作");
const isLockedOut = ref(false);
const isSafeMode = ref(false); 

const showAlarm = ref(false);
const lockoutTimeText = ref(""); 

const closeAlarm = () => { 
	showAlarm.value = false; 
	uni.setStorageSync('alarmAckTime', uni.getStorageSync('lockoutExpire'));
};

let pollTimer = null;
let pollCount = 0;

const toggleTheme = () => {
	isDarkMode.value = !isDarkMode.value;
	uni.setStorageSync('themeMode', isDarkMode.value ? 'dark' : 'light');
};

const getApiUrl = (action) => {
	if (action === 'get') {
		return `https://api.bemfa.com/api/device/v1/data/${BEMFA_TYPE}/get/?uid=${BEMFA_UID}&topic=${currentTopic.value}&_t=${Date.now()}`;
	} else {
		return `https://api.bemfa.com/api/device/v1/data/${BEMFA_TYPE}/push/get/?uid=${BEMFA_UID}&topic=${currentTopic.value}&_t=${Date.now()}`;
	}
};

const checkDeviceStatus = () => {
	if (!currentTopic.value) { isConnected.value = false; return; }
	uni.request({
		url: `https://api.bemfa.com/api/device/v1/status/?uid=${BEMFA_UID}&topic=${currentTopic.value}&type=${BEMFA_TYPE}&_t=${Date.now()}`,
		success: (res) => { 
			if (res.statusCode === 200 && res.data) {
			    isConnected.value = (res.data.status === "online"); 
			    uni.setStorageSync('globalOnlineStatus', isConnected.value);
            }
		}
	});
};

const checkGlobalStatus = () => {
	isSafeMode.value = uni.getStorageSync('isSafeMode') || false;
	const expireTime = uni.getStorageSync('lockoutExpire');
	
	if (expireTime && Date.now() < expireTime) {
		isLockedOut.value = true;
		const ackTime = uni.getStorageSync('alarmAckTime');
		
		if (expireTime !== ackTime) {
			const d = new Date(expireTime);
			lockoutTimeText.value = `${d.getHours().toString().padStart(2, '0')}:${d.getMinutes().toString().padStart(2, '0')}:${d.getSeconds().toString().padStart(2, '0')}`;
			showAlarm.value = true;
		}
	} else {
		isLockedOut.value = false;
		if (showAlarm.value) showAlarm.value = false; 
	}
};

const startPolling = () => {
	if (pollTimer) clearInterval(pollTimer);
	pollTimer = setInterval(() => {
		if(!currentTopic.value) return;
		if (pollCount % 3 === 0) { checkDeviceStatus(); }
        pollCount++;
		checkGlobalStatus(); 
		
		uni.request({
			url: getApiUrl('get'),
			success: (res) => {
				let latest = null;
				if (res.data && res.data.data && res.data.data.length > 0) {
					latest = res.data.data[0];
				} else if (res.data && (res.data.code === "40020" || res.data.msg)) {
					latest = res.data; 
				}

				if (latest && latest.msg) {
					const globalLastTime = uni.getStorageSync('globalLastMsgTime');
					if (latest.time && latest.time !== globalLastTime) {
						uni.setStorageSync('globalLastMsgTime', latest.time); 
						try {
							const data = JSON.parse(latest.msg);
							handleMcuResponse(data, latest.time); 
						} catch (e) {
							if(latest.msg.includes('alarm')){
								handleMcuResponse({ type: 'alarm' }, latest.time);
							}
						}
					}
				}
			}
		});
	}, 2000); 
};

const handleMcuResponse = (data, msgTime) => {
	if (data.type === 'safe_mode_status') {
		const isOn = (data.state === 'on');
		uni.setStorageSync('isSafeMode', isOn);
		isSafeMode.value = isOn;
		latestLog.value = `安全模式已${isOn ? '开启' : '关闭'}`;
	}
	if (data.type === 'unlock') {
		let methodStr = "未知";
		if (data.method === 'fp') methodStr = "指纹";
		else if (data.method === 'pwd') methodStr = "密码";
		else if (data.method === 'tmp') methodStr = "临时密码";
		else if (data.method === 'app') methodStr = "远程";
		else if (data.method === 'card') methodStr = "刷卡";
		else if (data.method === 'pAf') methodStr = "双重认证";
		
		const uid = data.id !== undefined ? data.id : 0;
		const idText = (uid === 0 || uid === '0' || uid === null || uid === undefined) ? '管理员' : `ID: ${uid}`;
		latestLog.value = `${methodStr}开锁成功 (${idText})`;
	}

	if (data.type === 'alarm') {
		let logTimeStr = data.time || msgTime;
		const msgTimestamp = logTimeStr ? new Date(logTimeStr.replace(/-/g, '/')).getTime() : Date.now();
		
		// 🚀 新逻辑：超过 1 分钟，不锁死，只弹系统提示框
		if (Date.now() - msgTimestamp > 60000) {
			uni.showModal({
				title: '历史安全提醒',
				content: '系统检测到在刚才发生过多次开锁失败，请注意门锁安全！',
				showCancel: false
			});
			latestLog.value = "历史警告：多次验证错误";
			return; // 直接退出，不执行下面的锁死代码！
		}
		
		// 🚀 1分钟以内的实时报警，执行霸屏锁定弹窗
		latestLog.value = "警告：多次验证错误！";
		const expireTs = msgTimestamp + 60000;
		uni.setStorageSync('lockoutExpire', expireTs);
		uni.removeStorageSync('alarmAckTime'); 
		
		checkGlobalStatus(); 
		uni.vibrateLong(); 
	}
};

const sendUnlockCmd = () => {
	if (!currentTopic.value) return uni.showToast({ title: '请先前往设备管理绑定设备', icon: 'none' });
	if (!isConnected.value) return uni.showToast({ title: '设备离线', icon: 'none' });
	if (isSafeMode.value) return uni.showToast({ title: '安全模式下禁用远程开锁', icon: 'none' });
	if (isLockedOut.value) return uni.showToast({ title: '门锁已锁定，请稍后再试', icon: 'none' });

	isUnlocking.value = true;
	latestLog.value = "正在发送开锁指令...";
	
	uni.request({
		url: getApiUrl('push'),
		method: 'GET',
		data: { msg: JSON.stringify({ cmd: "open", user: "admin" }) },
		success: (res) => {
			if (res.statusCode === 200) { latestLog.value = "指令已下发"; } 
			else { latestLog.value = "发送失败，请重试"; }
		},
		fail: () => { latestLog.value = "网络异常"; },
		complete: () => { setTimeout(() => { isUnlocking.value = false; }, 9500); }
	});
};

const goToUsers = () => { uni.navigateTo({ url: '/pages/users/users' }); };
const goToHistory = () => { uni.navigateTo({ url: '/pages/history/history' }); };

onShow(() => {
	isDarkMode.value = (uni.getStorageSync('themeMode') === 'dark');
	const savedDevice = uni.getStorageSync('currentDevice');
	if (savedDevice && savedDevice.topic) {
		currentTopic.value = savedDevice.topic;
		currentDeviceName.value = savedDevice.name;
		checkDeviceStatus(); 
		checkGlobalStatus(); 
		startPolling(); 
	} else {
		currentDeviceName.value = "未选择设备";
	}
});

onHide(() => {
	if (pollTimer) { clearInterval(pollTimer); pollTimer = null; }
});
</script>

<style>
page { background-color: #f0f2f5; font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", sans-serif; }
.container { display: flex; flex-direction: column; align-items: center; padding: 30px 20px; min-height: 100vh; box-sizing: border-box; transition: background-color 0.3s;}
.status-bar { width: 100%; display: flex; justify-content: space-between; align-items: center; margin-bottom: 50px; background: #fff; padding: 15px 20px; border-radius: 12px; box-shadow: 0 4px 12px rgba(0,0,0,0.05); box-sizing: border-box; transition: all 0.3s; }
.title { font-size: 18px; font-weight: bold; color: #333; }
.status-right { display: flex; flex-direction: column; align-items: flex-end; gap: 6px; }
.theme-switch { background: #f0f2f5; padding: 4px 10px; border-radius: 20px; font-size: 12px; color: #666; transition: all 0.3s;}
.status-indicator { display: flex; align-items: center; }
.dot { width: 10px; height: 10px; border-radius: 50%; background-color: #ff4d4f; margin-right: 8px; box-shadow: 0 0 8px rgba(255, 77, 79, 0.5); transition: all 0.3s; }
.dot.online { background-color: #52c41a; box-shadow: 0 0 8px rgba(82, 196, 26, 0.5); }
.status-text { font-size: 14px; color: #666; font-weight: 500; }
.unlock-btn-wrapper { margin-bottom: 50px; }
.unlock-btn { width: 220px; height: 220px; border-radius: 50%; background: linear-gradient(145deg, #1890ff, #096dd9); display: flex; flex-direction: column; justify-content: center; align-items: center; box-shadow: 0 15px 35px rgba(24, 144, 255, 0.3), inset 0 -5px 15px rgba(0,0,0,0.1); border: none; transition: transform 0.1s, box-shadow 0.1s; }
.unlock-btn:active:not(.disabled) { transform: scale(0.96); box-shadow: 0 10px 20px rgba(24, 144, 255, 0.2); }
.unlock-btn.disabled { background: linear-gradient(145deg, #d9d9d9, #bfbfbf); box-shadow: 0 10px 25px rgba(0,0,0,0.1); }
.unlock-btn.locked { background: linear-gradient(145deg, #ff4d4f, #cf1322); box-shadow: 0 15px 35px rgba(255, 77, 79, 0.3); animation: shake 0.5s infinite; }
.unlock-btn.safe { background: linear-gradient(145deg, #52c41a, #389e0d); box-shadow: 0 15px 35px rgba(82, 196, 26, 0.3); }

/* 一键开锁文字上移一个字高度 */
.btn-icon { font-size: 60px; margin-bottom: 0px; text-shadow: 0 2px 5px rgba(0,0,0,0.2); transform: translateY(-10px); }
.btn-text { font-size: 20px; color: #fff; font-weight: bold; letter-spacing: 2px; text-shadow: 0 2px 4px rgba(0,0,0,0.2); transform: translateY(-10px); }

/* 操作动态框缩小固定75px高度，去冒号，字号统一 */
.log-box { width: 100%; height: 75px; background: #fff; border-radius: 12px; box-shadow: 0 4px 12px rgba(0,0,0,0.03); margin-bottom: 25px; box-sizing: border-box; display: flex; flex-direction: column; justify-content: center; align-items: center; transition: all 0.3s;}
.log-title { font-size: 15px; color: #999; margin-bottom: 4px; }
.log-content { font-size: 15px; font-weight: bold; color: #1890ff; text-align: center; }

/* 设备管理和历史记录按钮高度强行等于75px */
.action-group { width: 100%; display: flex; justify-content: space-around; gap: 15px; }
.action-btn { flex: 1; height: 75px; display: flex; align-items: center; justify-content: center; line-height: 1; background: #fff; color: #333; font-size: 16px; border-radius: 12px; box-shadow: 0 4px 12px rgba(0,0,0,0.03); border: 1px solid #eee; transition: all 0.3s; padding: 0;}
.action-btn:active { background: #f9f9f9; }

/* ================== 深色模式样式 ================== */
.container.dark-mode { background-color: #222222; }
.dark-mode .status-bar, .dark-mode .log-box, .dark-mode .action-btn { background-color: #333333; border-color: #444; }
.dark-mode .title, .dark-mode .status-text, .dark-mode .action-btn { color: #fdfdfd; }
.dark-mode .log-title { color: #aaa; }
.dark-mode .theme-switch { background: #444; color: #fdfdfd; }
.dark-mode .alarm-box { background-color: #333333; border-top-color: #cf1322; }
.dark-mode .alarm-title, .dark-mode .alarm-desc { color: #fdfdfd; }
.dark-mode .alarm-time-badge { background: #444; color: #ff4d4f; border-color: #cf1322;}
.dark-mode .log-content { color: #40a9ff; } 

@keyframes shake { 0% { transform: translateX(0); } 25% { transform: translateX(-5px); } 50% { transform: translateX(5px); } 75% { transform: translateX(-5px); } 100% { transform: translateX(0); } }

.alarm-overlay { position: fixed; top: 0; left: 0; right: 0; bottom: 0; background: rgba(0, 0, 0, 0.75); z-index: 9999; display: flex; justify-content: center; align-items: center; }
.alarm-box { background: #fff; width: 80%; padding: 35px 25px; border-radius: 16px; text-align: center; box-shadow: 0 10px 30px rgba(255, 77, 79, 0.4); border-top: 6px solid #ff4d4f;}
.alarm-icon { font-size: 65px; display: block; margin-bottom: 10px; animation: heartbeat 1s infinite; }
.alarm-title { font-size: 24px; font-weight: bold; color: #ff4d4f; display: block; margin-bottom: 15px; }
.alarm-desc { font-size: 15px; color: #333; line-height: 1.6; display: block; margin-bottom: 15px; font-weight: bold;}
.alarm-time-badge { background: #fff1f0; color: #ff4d4f; border: 1px dashed #ffa39e; padding: 6px 15px; border-radius: 20px; font-size: 14px; font-weight: bold; margin-bottom: 25px; display: inline-block; }
.alarm-btn { background: #ff4d4f; color: #fff; font-weight: bold; border-radius: 25px; line-height: 2.8; font-size: 16px;}
@keyframes heartbeat { 0% { transform: scale(1); } 50% { transform: scale(1.15); } 100% { transform: scale(1); } }
</style>