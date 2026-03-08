<template>
	<view class="container" :class="{'dark-mode': isDarkMode}">
		<view class="header-card">
			<view class="header-text">
				<text class="title">设备控制中心</text>
				<text class="subtitle">设备：{{ currentDeviceName }}</text>
				<text class="status-badge" :class="{'online': isConnected, 'offline': !isConnected}">
					{{ isConnected ? '● 设备在线' : '○ 设备离线' }}
				</text>
			</view>
			<view class="header-actions">
				<button class="btn-unlock" @click="handleRemoteUnlock" 
						:disabled="loading || isLockedOut || isSafeMode" v-if="isConnected" 
						:class="{'locked': isLockedOut, 'safe': isSafeMode && !isLockedOut}">
					{{ isLockedOut ? '🚫 系统锁定' : (isSafeMode ? '🛡️ 安全模式' : (loading ? '运转中...' : '🔓 远程开锁')) }}
				</button>
				<button class="btn-switch" @click="openDeviceModal">🔄 切换设备</button>
			</view>
		</view>

		<template v-if="isConnected">
			<view class="section safe-mode-section">
				<view class="section-header-row" style="margin-bottom: 0; border-bottom: none;">
					<view class="title-wrap">
						<text class="section-title">🛡️ 安全模式</text>
						<text class="section-desc" style="display:block; font-size:12px; margin-top:4px;">开启后需密码和指纹物理验证，远程开锁将失效</text>
					</view>
					<switch :checked="isSafeMode" :disabled="isLockedOut && isSafeMode" @change="toggleSafeMode" color="#52c41a" style="transform:scale(0.9)"/>
				</view>
			</view>

			<view class="section temp-user-section" :class="{'disabled-section': isSafeMode}">
				<view class="section-header-row" style="border-bottom: none; padding-bottom: 0; margin-bottom: 15px;">
					<view class="title-wrap">
						<text class="section-title">🔑 临时访客密码</text>
						<text class="section-desc" style="display:block; font-size:12px; margin-top:4px;">最多创建5个，需门锁验证后生效</text>
					</view>
					<button class="btn-mini delete" @click="resetAllTempPwds" style="margin: 0; height: 30px; line-height: 30px;">一键清空</button>
				</view>
				
				<view class="config-box">
					<view class="add-pwd-form">
						<view class="days-input-wrap">
						    <text class="days-label">有效时间:</text>
						    <input class="days-input" type="number" v-model="tempPwdDays" min="0" max="30" />
						    <text class="days-label">天</text>
						    <input class="days-input" type="number" v-model="tempPwdHours" min="0" max="23" style="margin-left:10px;" />
						    <text class="days-label">小时</text>
						</view>
						<button class="btn-generate-pwd" @click="generateTempPwd" :disabled="isSafeMode || tempPwds.length >= 5">
							{{ tempPwds.length >= 5 ? '名额已满' : '生成并下发' }}
						</button>
					</view>
					
					<view class="pwd-list">
						<view class="temp-pwd-row" v-for="item in tempPwds" :key="item.pwd">
							<view class="pwd-info">
								<text class="pwd-number">{{ item.pwd }}</text>
								<text class="pwd-status pending" v-if="item.status === 'pending'">⏳ 等待确认创建...</text>
								<text class="pwd-status pending" v-else-if="item.status === 'deleting'">🗑️ 等待确认删除...</text>
								<text class="pwd-status pending" v-else-if="item.status === 'timeout'" style="color: #ff4d4f;">⚠️ 状态未知，正在同步...</text>
								<text class="pwd-status active" v-else>✅ {{ getRemainText(item.expireAt) }}</text>
							</view>
							<button class="btn-del-pwd" @click="deleteTempPwd(item.pwd)" :disabled="item.status === 'deleting' || item.status === 'pending'">删除</button>
						</view>
						<view v-if="tempPwds.length === 0" class="empty-state">暂无有效的临时密码</view>
					</view>
				</view>
			</view>

			<view class="section warning-section" v-if="unnamedList.length > 0">
				<view class="section-header">
					<text class="section-title" style="color: #ff4d4f;">⚠️ 发现新指纹</text>
					<text class="section-desc">请为新录入的指纹设置身份</text>
				</view>
				<view class="list-item unnamed" v-for="item in unnamedList" :key="'un_'+item.id">
					<view class="item-left">
						<text class="icon-new">NEW</text>
						<view class="fp-info">
							<text class="fp-name highlight">指纹 ID: {{ item.id }}</text>
							<text class="fp-time" v-if="item.timestamp">录入: {{ formatTime(item.timestamp) }}</text>
							<text class="fp-time" v-else>来源: 硬件同步</text>
						</view>
					</view>
					<button class="btn-primary" @click="openAliasModal(item.id, '', item.db_id)" style="margin-top:0;">立即命名</button>
				</view>
			</view>

			<view class="section">
				<view class="section-header-row">
					<text class="section-title">👨‍👩‍👧‍👦 成员指纹管理</text>
					<view class="sync-wrap" @click="syncDeviceData">
						<text class="sync-icon">🔄</text>
						<text class="sync-text">刷新</text>
					</view>
				</view>
				
				<view class="list-item" v-for="item in namedList" :key="item._id">
					<view class="item-left">
						<view class="avatar-circle">{{ item.alias.charAt(0) }}</view>
						<view class="fp-info">
							<text class="fp-name">{{ item.alias }}</text>
							<text class="fp-id">硬件ID: {{ item.fp_id }}</text>
						</view>
					</view>
					<view class="item-right" style="display: flex;">
						<button class="btn-mini edit" @click="openAliasModal(item.fp_id, item.alias, item._id)">改名</button>
						<button class="btn-mini delete" @click="confirmDelete(item.fp_id)">删除</button>
					</view>
				</view>
				<view v-if="namedList.length === 0" class="empty-state"><text>暂无成员，请先录入或同步</text></view>
			</view>

			<view class="section history-section">
				<text class="section-title">📅 开锁日志</text>
				<view class="config-box mt-20" style="margin-bottom: 0;">
					<button class="btn-outline full-width" @click="goToHistory">📄 查看详细开锁记录</button>
				</view>
			</view>

			<view class="section wifi-section">
				<text class="section-title">🛠️ 高级维护</text>
				<view class="config-box mt-20">
					<text class="sub-header">💾 SD卡测试</text>
					<view class="btn-row">
						<button class="btn-outline full-width" @click="requestSdData">📄 读取SD卡末尾日志</button>
					</view>
				</view>
			</view>
		</template>

		<view class="offline-container" v-else>
			<view class="empty-state offline-box">
				<view class="offline-icon-wrapper">
					<text class="offline-icon-wifi">📶</text>
					<view class="slash-line"></view>
				</view>
				<text class="offline-text">设备处于离线状态</text>
				<text class="offline-subtext">无法远程控制。请检查设备电源，或使用下方的“离线配网”重新连接网络。</text>
			</view>

			<view class="section ap-config-section">
				<view class="section-header">
					<text class="section-title">📡 离线热点配网</text>
					<text class="section-desc">直连门锁局域网配置 WiFi</text>
				</view>
				<view class="step-guide">
					<text class="step-text">1. 唤醒门锁，输入管理员密码进入「AP 配网模式」</text>
					<text class="step-text">2. 手机连接门锁发出的热点 (如 SmartLock_xxx)</text>
					<text class="step-text">3. 确认手机连上热点后，输入下方信息并发送</text>
					<text class="step-text">不要开启流量，即使手机提示“这个WiFi没有互联网”</text>
					<text class="step-text">始终保持连接门锁热点,若无响应重启APP重试	  </text>
				</view>
				<view class="config-box mt-20">
									<input class="input-box" type="text" v-model="apWifiSSID" placeholder="请输入家里的 WiFi 名称" maxlength="31" />
									
									<view class="pwd-input-wrap">
										<input class="input-box no-margin" type="text" v-model="apWifiPWD" placeholder="请输入 WiFi 密码" :password="!showWifiPwd" maxlength="31" />
										<image class="eye-icon" @click="showWifiPwd = !showWifiPwd" :src="showWifiPwd ? iconEyeOpen : iconEyeClosed" mode="aspectFit"></image>
									</view>

					<button class="btn-primary full-width" @click="sendApWifiCmd" :loading="isApConfiguring">{{ isApConfiguring ? '发送中...' : '发送配网指令' }}</button>
				</view>
			</view>
		</view>

		<view class="modal-mask" v-if="showModal">
			<view class="modal-content">
				<text class="modal-title">设置昵称 (ID:{{ currentEditId }})</text>
				<input class="modal-input" type="text" v-model="currentAlias" placeholder="例如：爸爸、保洁阿姨" />
				<view class="modal-btns">
					<button class="btn-cancel" @click="showModal = false">取消</button>
					<button class="btn-confirm" @click="saveAlias">保存生效</button>
				</view>
			</view>
		</view>

		<view class="modal-mask" v-if="showSdModal">
			<view class="modal-content large">
				<view class="modal-header-row">
					<text class="modal-title-left">💾 SD卡末尾日志</text>
					<button class="btn-close-mini" @click="showSdModal = false">关闭</button>
				</view>
				
				<scroll-view scroll-y class="log-scroll-box">
					<text class="log-text">{{ sdLogContent || '暂无数据或读取中...' }}</text>
					
					<view class="log-legend">
						<view class="legend-divider"></view> <text class="legend-title">📖 日志格式阅读指南</text>
						
						<text class="legend-subtitle">1. 🔓 开锁成功记录 (unlock)</text>
						<text class="legend-item">· [unlock] fp ID:1 (指纹开锁, ID代表编号)</text>
						<text class="legend-item">· [unlock] pwd ID:0 (固定密码开锁)</text>
						<text class="legend-item">· [unlock] app ID:0 (App远程开锁)</text>
						<text class="legend-item">· [unlock] tmp ID:0 (临时密码开锁)</text>
						<text class="legend-item">· [unlock] card ID:0 (刷卡开锁,ID代表编号)</text>
						<text class="legend-item">· [unlock] pAf ID:0 (双重认证开锁)</text>
						
						<text class="legend-subtitle mt-10">2. 🚨 安全警告/锁定 (alarm)</text>
						<text class="legend-item">· [alarm] pwd ID:0 (多次密码错误导致锁定)</text>
						<text class="legend-item">· [alarm] fp ID:0 (多次指纹错误导致锁定)</text>
						
						<text class="legend-subtitle mt-10">3. 👆 发现新指纹 (new_fp)</text>
						<text class="legend-item">· [new_fp]  ID:5 (新录入指纹, ID为硬件编号)</text>
					</view>
				</scroll-view>
			</view>
		</view>

		<view class="modal-mask" v-if="showDeviceModal">
			<view class="modal-content">
				<text class="modal-title">绑定目标设备</text>
				<input class="modal-input" type="text" v-model="inputDeviceName" placeholder="设备主题名称" focus />
				<view class="modal-btns">
					<button class="btn-cancel" @click="showDeviceModal = false">取消</button>
					<button class="btn-confirm" @click="confirmSwitchDevice">确认连接</button>
				</view>
			</view>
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
const currentDeviceName = ref(''); 
const isConnected = ref(uni.getStorageSync('globalOnlineStatus') || false); 
const isDarkMode = ref(uni.getStorageSync('themeMode') === 'dark');

const getApiUrl = (action) => {
	if (action === 'get') return `https://api.bemfa.com/api/device/v1/data/${BEMFA_TYPE}/get/?uid=${BEMFA_UID}&topic=${currentTopic.value}&_t=${Date.now()}`;
	else return `https://api.bemfa.com/api/device/v1/data/${BEMFA_TYPE}/push/get/?uid=${BEMFA_UID}&topic=${currentTopic.value}&_t=${Date.now()}`;
};

const namedList = ref([]);
const unnamedList = ref([]);
const loading = ref(false);

const isLockedOut = ref(false);
const isSafeMode = ref(false); 
const isManualTogglingSafeMode = ref(false); 

const tempPwds = ref([]); 
const tempPwdDays = ref(0); 
const tempPwdHours = ref(1);
const apWifiSSID = ref('');
const apWifiPWD = ref('');
const isApConfiguring = ref(false);

const showWifiPwd = ref(false);
const iconEyeOpen = "data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23888888' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'%3E%3Cpath d='M1 12s4-8 11-8 11 8 11 8-4 8-11 8-11-8-11-8z'/%3E%3Ccircle cx='12' cy='12' r='3'/%3E%3C/svg%3E";
const iconEyeClosed = "data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23888888' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'%3E%3Cpath d='M17.94 17.94A10.07 10.07 0 0 1 12 20c-7 0-11-8-11-8a18.45 18.45 0 0 1 5.06-5.94M9.9 4.24A9.12 9.12 0 0 1 12 4c7 0 11 8 11 8a18.5 18.5 0 0 1-2.16 3.19m-6.72-1.07a3 3 0 1 1-4.24-4.24'/%3E%3Cline x1='1' y1='1' x2='23' y2='23'/%3E%3C/svg%3E";

const showModal = ref(false);
const showSdModal = ref(false);
const showDeviceModal = ref(false); 
const sdLogContent = ref('');
const currentEditId = ref(null);
const currentAlias = ref('');
const currentDbId = ref(null);
const inputDeviceName = ref('');

const showAlarm = ref(false);
const lockoutTimeText = ref(""); 
const closeAlarm = () => { 
	showAlarm.value = false; 
	uni.setStorageSync('alarmAckTime', uni.getStorageSync('lockoutExpire'));
};

let pollTimer = null;
let pollCount = 0; 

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

const toggleSafeMode = async (e) => {
	const desiredVal = e.detail.value;
	if (isLockedOut.value && desiredVal === false) {
		uni.showToast({ title: '系统已被锁定，严禁关闭！', icon: 'none' });
		isSafeMode.value = false; setTimeout(() => { isSafeMode.value = true; }, 50); return;
	}
	isManualTogglingSafeMode.value = true; 
	
	uni.showLoading({ title: '等待验证...', mask: true });
	
	setTimeout(() => {
		if (isManualTogglingSafeMode.value) {
			isManualTogglingSafeMode.value = false; 
			uni.showToast({ title: '网络波动，正在核实安全模式状态...', icon: 'none' });
			sendToLock({ cmd: "query_safe_mode" }).catch(()=>{
			    if (uni.hideLoading) uni.hideLoading();
				isSafeMode.value = !desiredVal; 
				setTimeout(() => { isSafeMode.value = !desiredVal; }, 50);
			});
		}
	}, 3500); 
	
	try {
		await sendToLock({ cmd: desiredVal ? "safe_mode_on" : "safe_mode_off" });
	} catch(err) {
		isManualTogglingSafeMode.value = false; if (uni.hideLoading) uni.hideLoading();
		isSafeMode.value = !desiredVal; setTimeout(() => { isSafeMode.value = !desiredVal; }, 50);
		uni.showToast({ title: '发送指令失败', icon: 'none' });
	}
};

const resetAllTempPwds = () => {
	uni.showModal({
		title: '强制重置',
		content: '将所有临时密码？',
		success: async (res) => {
			if (res.confirm) {
				tempPwds.value = [];
				uni.removeStorageSync('tempPwds');
				uni.showToast({ title: '已清空', icon: 'success' });
				
				try {
					await sendToLock({ cmd: "clear_all_temp_pwd" });
				} catch (e) {
					console.log("单片机清空指令发送失败，可能设备离线");
				}
			}
		}
	});
};

const generateTempPwd = async () => {
    if (isSafeMode.value || tempPwds.value.length >= 5) return;
    
    const days = parseInt(tempPwdDays.value) || 0;
    const hours = parseInt(tempPwdHours.value) || 0;
    
    // 校验输入合法性
    if (days === 0 && hours === 0) return uni.showToast({ title: '时间不能为0', icon: 'none' });
    if (hours < 0 || hours > 23) return uni.showToast({ title: '小时请填0~23', icon: 'none' });

    const pwd = Date.now().toString().slice(-6);
    
    // 【核心】前端计算准确的绝对毫秒时间戳
    const expireAt = Date.now() + (days * 86400 + hours * 3600) * 1000;
    
    tempPwds.value.push({ pwd: pwd, days: days, hours: hours, expireAt: expireAt, status: 'pending' });
    uni.setStorageSync('tempPwds', tempPwds.value);
    
    uni.showLoading({ title: '发送中...', mask: true });
    
    setTimeout(() => {
            const idx = tempPwds.value.findIndex(p => p.pwd === pwd && p.status === 'pending');
            if (idx > -1) {
                // 不再暴力删除，而是标记为状态未知
                tempPwds.value[idx].status = 'timeout'; 
                uni.setStorageSync('tempPwds', tempPwds.value);
                uni.showToast({ title: '网络延迟，正在向门锁核实...', icon: 'none' });
                
                // 主动向门锁发送查询指令，对齐真实数据
                sendToLock({ cmd: "query_temp_pwds" }).catch(()=>{
                    if (uni.hideLoading) uni.hideLoading();
                });
            }
        }, 8000);
    try {
        // 下发给门锁时带上 hours 参数
        await sendToLock({ cmd: "add_temp_pwd", pwd: pwd, days: days, hours: hours });
    } catch(err) {
        const idx = tempPwds.value.findIndex(p => p.pwd === pwd && p.status === 'pending');
        if (idx > -1) {
            tempPwds.value.splice(idx, 1);
            uni.setStorageSync('tempPwds', tempPwds.value);
        }
    }
};

const deleteTempPwd = async (pwdStr) => {
	const item = tempPwds.value.find(p => p.pwd === pwdStr);
	if (!item) return;
	item.status = 'deleting'; uni.setStorageSync('tempPwds', tempPwds.value);
	
	uni.showLoading({ title: '删除中...', mask: true });
	
	setTimeout(() => {
		const checkItem = tempPwds.value.find(p => p.pwd === pwdStr);
		if (checkItem && checkItem.status === 'deleting') {
			uni.showToast({ title: '核实删除状态中...', icon: 'none' });
			sendToLock({ cmd: "query_temp_pwds" }).catch(()=>{
			    if (uni.hideLoading) uni.hideLoading();
			});
		}
	}, 8000); 
	
	try {
		await sendToLock({ cmd: "del_temp_pwd", pwd: pwdStr });
	} catch(e) {
		if (uni.hideLoading) uni.hideLoading(); 
		item.status = 'active'; uni.setStorageSync('tempPwds', tempPwds.value);
		uni.showToast({ title: '删除失败', icon: 'none' });
	}
};

const getRemainText = (expireAt) => {
    const diff = expireAt - Date.now();
    if (diff <= 0) return '已过期';
    
    const d = Math.floor(diff / 86400000);
    const h = Math.floor((diff % 86400000) / 3600000);
    const m = Math.floor((diff % 3600000) / 60000);
    
    if (d > 0) return `剩余 ${d} 天 ${h} 小时`;
    if (h > 0) return `剩余 ${h} 小时 ${m} 分钟`;
    return `剩余 ${m} 分钟`;
};
const openDeviceModal = () => { inputDeviceName.value = currentTopic.value; showDeviceModal.value = true; };

const confirmSwitchDevice = () => {
	const topic = inputDeviceName.value.trim();
	if (!topic) return uni.showToast({ title: '名称不能为空', icon: 'none' });
	if (topic === currentTopic.value) { showDeviceModal.value = false; return; }
	uni.removeStorageSync('globalLastMsgTime'); 
	currentTopic.value = topic; currentDeviceName.value = topic; isConnected.value = false; 
	uni.setStorageSync('currentDevice', { topic: topic, name: topic });
	showDeviceModal.value = false; 
	uni.showToast({ title: '设备切换成功', icon: 'success' });
	restartPageLogic();
};

const restartPageLogic = () => {
	if (pollTimer) clearInterval(pollTimer);
	namedList.value = []; unnamedList.value = [];
	checkDeviceStatus(); fetchData(); startPolling();
};

const sendApWifiCmd = () => {
	if (!apWifiSSID.value || !apWifiPWD.value) return uni.showToast({ title: '请填写完整', icon: 'none' });
	isApConfiguring.value = true;
	uni.request({
		url: `http://192.168.4.1:8080/config`, method: 'GET', data: { ssid: apWifiSSID.value, pwd: apWifiPWD.value },
		timeout: 5000,
		success: (res) => { 
			uni.showModal({ title: '成功', content: '配网指令已发送给门锁', showCancel: false }); 
			apWifiPWD.value = ''; 
		},
		fail: () => {
			uni.showToast({ title: '发送失败，请确认已连接门锁热点', icon: 'none' });
		},
		complete: () => { isApConfiguring.value = false; }
	});
};

const sendToLock = (commandObj) => {
	return new Promise((resolve, reject) => {
		if (!currentTopic.value) return reject(new Error("未绑定设备"));
		if (!isConnected.value) return reject(new Error("设备离线"));
		uni.request({
			url: getApiUrl('push'), method: 'GET', data: { msg: JSON.stringify(commandObj) },
			success: (res) => { if (res.statusCode === 200) resolve(res); else reject(new Error("发送失败")); },
			fail: reject
		});
	});
};

const startPolling = () => {
	if (pollTimer) clearInterval(pollTimer);
	pollTimer = setInterval(() => {
		if(!currentTopic.value) return;
		if (pollCount % 3 === 0) checkDeviceStatus(); 
        pollCount++;
		checkGlobalStatus(); 
		uni.request({
			url: getApiUrl('get'),
			success: (res) => {
				let latest = null;
				if (res.data && res.data.data && res.data.data.length > 0) latest = res.data.data[0];
				else if (res.data && (res.data.code === "40020" || res.data.msg)) latest = res.data; 

				if (latest && latest.msg) {
					const globalLastTime = uni.getStorageSync('globalLastMsgTime');
					const globalLastMsg = uni.getStorageSync('globalLastMsgText'); 
					
					if (latest.time !== globalLastTime || latest.msg !== globalLastMsg) {
						uni.setStorageSync('globalLastMsgTime', latest.time); 
						uni.setStorageSync('globalLastMsgText', latest.msg); 
						try { 
							handleMcuResponse(JSON.parse(latest.msg), latest.time); 
						} catch (e) { 
										if(latest.msg.includes('alarm')) {
											handleMcuResponse({ type: 'alarm' }, latest.time); 
										} else if (latest.msg.includes('sd_log')) {
											let extContent = "提取内容异常，但通讯已建立";
											const match = latest.msg.match(/"content"\s*:\s*"(.*?)"/);
											if(match && match[1]) extContent = match[1];
											handleMcuResponse({ type: 'sd_log', content: extContent }, latest.time);
										} else if (latest.msg.includes('tpl')) {
											// 新增 tpl 格式的极速救援，无视 JSON 括号报错强行提取数据
											let extD = "";
											const match = latest.msg.match(/"d"\s*:\s*"(.*?)"/);
											if(match && match[1]) extD = match[1];
											handleMcuResponse({ type: 'tpl', d: extD }, latest.time);
										}
									}
					}
				}
			}
		});
	}, 1500); 
};

const handleMcuResponse = (data, msgTime) => {
	if (data.type === 'safe_mode_status') {
	    if (uni.hideLoading) uni.hideLoading(); 
		const isOn = data.state === 'on'; 
		uni.setStorageSync('isSafeMode', isOn); 
		
		if (isSafeMode.value !== isOn) {
		    isSafeMode.value = isOn;
		}
		
		if (isManualTogglingSafeMode.value) { 
			isManualTogglingSafeMode.value = false; 
			uni.showToast({ title: isOn ? '安全模式已开启' : '安全模式已关闭', icon: 'success' });
		}
	}

	if (data.type === 'alarm') {
		let logTimeStr = data.time || msgTime;
		const msgTimestamp = logTimeStr ? new Date(logTimeStr.replace(/-/g, '/')).getTime() : Date.now();
		
		if (Date.now() - msgTimestamp > 60000) {
			uni.showModal({
				title: '历史安全提醒',
				content: '系统检测到在刚才发生过多次开锁失败，请注意门锁安全！',
				showCancel: false
			});
			return; 
		}
		
		const expireTs = msgTimestamp + 60000;
		uni.setStorageSync('lockoutExpire', expireTs);
		uni.removeStorageSync('alarmAckTime'); 
		
		checkGlobalStatus(); 
		uni.vibrateLong(); 
	}
	
		if (data.type === 'tpl') {
	    if (uni.hideLoading) uni.hideLoading();
	    const syncedList = [];
	    
	    if (data.d && typeof data.d === 'string' && data.d.length > 0) {
	        const items = data.d.split(','); // 按逗号拆分出多个密码项
	        items.forEach(item => {
	            const parts = item.split('-'); // 按连字符拆分出：密码 - 剩余秒数
	            if (parts.length === 2) {
	                syncedList.push({
	                    pwd: parts[0],
	                    // 当前 App 的绝对毫秒 + 单片机传回来的剩余秒数 * 1000 = 完美对齐的绝对过期时间
	                    expireAt: Date.now() + (parseInt(parts[1]) * 1000), 
	                    status: 'active'
	                });
	            }
	        });
	    }
	    
		tempPwds.value = [...syncedList]; 
		uni.setStorageSync('tempPwds', tempPwds.value);
	}
	
	if (data.type === 'temp_pwd_status') {
	    uni.hideLoading();
	    if (data.action === 'add' && data.status === 'success') {
	        const item = tempPwds.value.find(p => String(p.pwd) === String(data.pwd));
	        if (item) { 
	            item.status = 'active'; 
	            tempPwds.value = [...tempPwds.value]; 
	            uni.setStorageSync('tempPwds', tempPwds.value); 
	           
	            uni.showToast({ title: '临时密码下发成功', icon: 'success' });
	        }
	    }
	    if (data.action === 'del' && data.status === 'success') {
	        tempPwds.value = tempPwds.value.filter(p => String(p.pwd) !== String(data.pwd)); 
	        uni.setStorageSync('tempPwds', tempPwds.value);
	        uni.showToast({ title: '临时密码删除成功', icon: 'success' });
	    }
	   
	    if (data.action === 'clear_all' && data.status === 'success') {
	        tempPwds.value = [];
	        uni.removeStorageSync('tempPwds');
	        uni.showToast({ title: '设备端密码已全部清空', icon: 'success' });
	    }
	}
	if (data.type === 'fp_list' && Array.isArray(data.data)) { uni.hideLoading(); setTimeout(() => { fetchData(); }, 1000); }
	if (data.type === 'new_fp') { setTimeout(() => { fetchData(); }, 1500); }
	
	// 🚀【核心修复】：收到数据瞬间弹窗，不加任何延迟，极速响应！
	if (data.type === 'sd_log') { 
		if (uni.hideLoading) uni.hideLoading(); 
		
		if (data.content) {
			sdLogContent.value = data.content.replace(/\s*\|\|\s*/g, '\n');
		} else {
			sdLogContent.value = "SD卡内容为空";
		}
		
		showSdModal.value = true; 
	}
	
	if (data.type === 'error') { uni.hideLoading(); uni.showToast({ title: data.msg, icon: 'none' }); }
};

onShow(() => {
	isDarkMode.value = (uni.getStorageSync('themeMode') === 'dark'); 
	const savedDevice = uni.getStorageSync('currentDevice');
	const storedPwds = uni.getStorageSync('tempPwds');
	if (storedPwds) tempPwds.value = storedPwds;

	if (savedDevice && savedDevice.topic) {
		currentTopic.value = savedDevice.topic; currentDeviceName.value = savedDevice.name;
		checkDeviceStatus(); checkGlobalStatus(); fetchData(); startPolling(); 
		sendToLock({ cmd: "query_safe_mode" }).catch(()=>{});
		
		setTimeout(() => {
		    sendToLock({ cmd: "query_temp_pwds" }).catch(()=>{});
		}, 1500); 
	} else {
		currentDeviceName.value = "未选择设备";
	}
});

onHide(() => { if (pollTimer) { clearInterval(pollTimer); pollTimer = null; } });

const goToHistory = () => { uni.navigateTo({ url: '/pages/history/history' }); };

const fetchData = async () => {
	if(!currentTopic.value) return;
	try {
		const usersRes = await db.collection('lock_users').get();
		const allUsers = usersRes.result.data.filter(u => (!u.device_topic || u.device_topic === currentTopic.value));
		namedList.value = allUsers.filter(u => u.alias && u.alias.trim() !== "").sort((a,b) => a.fp_id - b.fp_id);
		unnamedList.value = allUsers.filter(u => !u.alias || u.alias.trim() === "").map(u => ({ id: u.fp_id, db_id: u._id, timestamp: u.create_date }));
	} catch(e) {}
};

const handleRemoteUnlock = () => {
	if (!isConnected.value || isSafeMode.value || isLockedOut.value) return;
	uni.showModal({
		title: '确认', content: `确定开启吗？`,
		success: async (res) => {
			if (res.confirm) {
				loading.value = true; 
				try { 
					await sendToLock({ cmd: "open", user: "admin" }); 
					uni.showToast({ title: '开锁指令已下发', icon: 'success' });
				} catch (e) {
					uni.showToast({ title: '指令发送失败', icon: 'none' });
				} finally { 
					setTimeout(() => { loading.value = false; }, 9500); 
				}
			}
		}
	})
};

const confirmDelete = (fpId) => {
	uni.showModal({
		title: '危险操作', content: `确定删除 (ID:${fpId}) 吗？`, confirmColor: '#ff4d4f',
		success: async (res) => {
			if (res.confirm) {
				uni.showLoading({ title: '处理中...', mask: true });
				
				setTimeout(() => { 
					if (uni.hideLoading) uni.hideLoading(); 
				}, 8000); 
				
				try {
					await sendToLock({ cmd: "del_fp", id: parseInt(fpId) });
					uni.hideLoading(); 
					uni.showToast({ title: '删除指令已下发', icon: 'success' });
					setTimeout(() => { fetchData(); }, 2000);
				} catch(e) { 
					uni.hideLoading(); 
					uni.showToast({ title: '删除指令发送失败', icon: 'none' });
				}
			}
		}
	});
};

const openAliasModal = (fpId, aliasStr, dbId) => { currentEditId.value = fpId; currentAlias.value = aliasStr || ''; currentDbId.value = dbId; showModal.value = true; };

const saveAlias = async () => {
	if (!currentAlias.value.trim() || !currentDbId.value) return;
	
	uni.showLoading({ title: '保存中...', mask: true });
	try {
		await db.collection('lock_users').doc(currentDbId.value).update({ alias: currentAlias.value });
		showModal.value = false; 
		uni.hideLoading();
		uni.showToast({ title: '命名成功', icon: 'success' });
		fetchData(); 
	} catch (e) {
		uni.hideLoading();
		uni.showToast({ title: '命名保存失败', icon: 'none' });
	}
};

const syncDeviceData = async () => {
	uni.showLoading({ title: '刷新数据...', mask: true });
	try {
		await fetchData();
		uni.showToast({ title: '刷新成功', icon: 'success' });
	} catch (e) {
		uni.showToast({ title: '刷新失败', icon: 'none' });
	} finally {
		uni.hideLoading();
	}
};

const requestSdData = async () => {
	if (!isConnected.value) return;
	// 1. 清理本地消息缓存，确保接下来的回复 100% 被捕获
	uni.removeStorageSync('globalLastMsgTime');
	uni.removeStorageSync('globalLastMsgText');
	// 开启 Loading 并且删除了后面的 ShowToast，这会让遮罩稳稳盖住，强迫用户等待单片机回应
	uni.showLoading({ title: '读取中...', mask: true }); 
	
	setTimeout(() => { 
		if (uni.hideLoading) uni.hideLoading(); 
	}, 15000); 
	
	try { 
		await sendToLock({ cmd: "read_sd_log" }); 
		// 这里删除了之前那个碍事的 Toast
	} catch (e) { 
		if (uni.hideLoading) uni.hideLoading(); 
		uni.showToast({ title: '发送失败，请检查网络', icon: 'none' });
	}
};

const formatTime = (ts) => {
	if(!ts) return ''; const d = new Date(ts);
	return `${d.getMonth()+1}-${d.getDate()} ${d.getHours()}:${d.getMinutes()}`;
};
</script>

<style>
page { background-color: #f5f7fa; }
.container { padding: 20px; min-height: 100vh; box-sizing: border-box; transition: background-color 0.3s; }
.header-card { background: linear-gradient(135deg, #3a7bd5, #00d2ff); padding: 35px 25px; min-height: 120px; border-radius: 16px; color: #fff; display: flex; justify-content: space-between; align-items: center; margin-bottom: 20px; box-shadow: 0 4px 15px rgba(58, 123, 213, 0.3); }
.title { font-size: 24px; font-weight: bold; margin-bottom: 10px; display: block; }
.subtitle { font-size: 14px; word-break: break-all; max-width: 150px; display: block; }
.status-badge { font-size: 12px; padding: 2px 8px; border-radius: 10px; margin-top: 8px; display: inline-block; font-weight: bold;}
.status-badge.online { background: rgba(82, 196, 26, 0.2); color: #b7eb8f; border: 1px solid rgba(82, 196, 26, 0.5); }
.status-badge.offline { background: rgba(255, 77, 79, 0.2); color: #ffa39e; border: 1px solid rgba(255, 77, 79, 0.5); }

.header-actions { display: flex; flex-direction: column; gap: 15px; }
.btn-unlock, .btn-switch { font-size: 14px; font-weight: bold; border-radius: 20px; border:none; line-height: 2.8; padding: 0; width: 130px; box-sizing: border-box; text-align: center; }
.btn-unlock { background: #fff; color: #3a7bd5; box-shadow: 0 4px 10px rgba(0,0,0,0.15); }
.btn-unlock.safe { background: #f6ffed !important; color: #52c41a !important; border: 1px solid #b7eb8f !important; box-shadow: none !important; opacity: 1 !important; }
.btn-unlock.locked { background: #ff4d4f; color: #fff; opacity: 0.9; box-shadow: none; border: none; }
.btn-switch { background: rgba(255, 255, 255, 0.15); color: #fff; border: 1px solid rgba(255, 255, 255, 0.4); }

.offline-box { background: #fff; border-radius: 12px; padding: 30px 20px; text-align: center; margin-bottom: 20px; box-shadow: 0 4px 12px rgba(0,0,0,0.03); }
.offline-icon-wrapper { position: relative; display: flex; justify-content: center; align-items: center; width: 60px; height: 60px; margin: 0 auto 15px auto; }
.offline-icon-wifi { font-size: 45px; color: #999; filter: grayscale(100%) opacity(0.6); }
.slash-line { position: absolute; width: 85%; height: 4px; background-color: #ff4d4f; transform: rotate(45deg); border-radius: 2px; box-shadow: 0 0 3px #fff; z-index: 2; }
.offline-text { font-size: 18px; font-weight: bold; color: #333; display: block; margin-bottom: 8px; }
.offline-subtext { font-size: 13px; color: #999; line-height: 1.5; padding: 0 10px;}

.ap-config-section { background: #e6f7ff; border: 1px solid #91d5ff; }
.step-guide { background: rgba(255,255,255,0.7); border-radius: 8px; padding: 12px; margin-top: 15px; }
.step-text { display: block; font-size: 13px; color: #555; line-height: 1.8; }
.ap-config-section .section-desc { font-size: 12px; color: #666; margin-top: 4px; display: block;}
.btn-primary { background: #1890ff; color: #fff; font-size: 15px; border-radius: 8px; line-height: 2.8; margin-top: 15px; }

.section { background: #fff; border-radius: 12px; padding: 15px; margin-bottom: 15px; transition: all 0.3s;}
.section-title { font-weight: bold; color: #333; }
.section-header-row { display: flex; justify-content: space-between; align-items: center; margin-bottom: 15px; border-bottom: 1px solid #eee; padding-bottom: 10px; }
.sync-wrap { display: flex; align-items: center; color: #1890ff; font-size: 14px; }
.sync-icon { margin-right: 4px; }
.list-item { display: flex; justify-content: space-between; align-items: center; padding: 12px 0; border-bottom: 1px solid #f5f5f5; transition: all 0.3s;}
.item-left { display: flex; align-items: center; }
.avatar-circle { width: 40px; height: 40px; background: #e6f7ff; color: #1890ff; border-radius: 50%; text-align: center; line-height: 40px; margin-right: 10px; font-weight: bold; }
.icon-new { background: #ff4d4f; color: #fff; font-size: 10px; padding: 2px 6px; border-radius: 4px; margin-right: 8px; }
.fp-info { display: flex; flex-direction: column; }
.fp-name { font-size: 15px; color: #333; }
.fp-name.highlight { color: #ff4d4f; font-weight: bold; }
.fp-id { font-size: 12px; color: #999; }
.fp-time { font-size: 12px; color: #ff7875; }
.btn-mini { font-size: 12px; padding: 0 10px; margin-left: 5px; line-height: 2.2; border-radius: 4px; border: none; }
.edit { background: #f0f5ff; color: #2f54eb; }
.delete { background: #fff1f0; color: #f5222d; }
.warning-section { background: #fff1f0; border: 1px solid #ffccc7; }
.config-box .sub-header { font-size: 14px; color: #666; margin-bottom: 8px; display: block; }

/* ================= 🚀 修复：输入框被压缩导致无法点击的问题 ================= */
.config-box .input-box { 
	background: #f9f9f9; 
	height: 44px;           
	line-height: 44px; 
	padding: 0 12px;        
	margin-bottom: 10px; 
	border-radius: 6px; 
	border: 1px solid #eee; 
	font-size: 14px; 
	transition: all 0.3s;
	box-sizing: border-box; 
	width: 100%;
}

.config-box .btn-outline { background: #fff; border: 1px solid #ddd; color: #666; font-size: 14px; line-height: 2.6; transition: all 0.3s;}
.config-box .btn-row { display: flex; gap: 10px; }
.mt-20 { margin-top: 20px; }
.empty-state { text-align: center; color: #999; padding: 10px; font-size: 13px; }
.modal-mask { position: fixed; top: 0; left: 0; right: 0; bottom: 0; background: rgba(0,0,0,0.5); z-index: 99; display: flex; justify-content: center; align-items: center; }
.modal-content { background: #fff; width: 80%; padding: 25px; border-radius: 12px; transition: all 0.3s;}
.modal-content.large { width: 90%; height: 60vh; display: flex; flex-direction: column; }
.modal-title { font-size: 18px; font-weight: bold; text-align: center; margin-bottom: 15px; display: block; }
.modal-input { border: 1px solid #ddd; padding: 10px; border-radius: 6px; margin-bottom: 20px; font-size: 16px; transition: all 0.3s;}
.modal-btns { display: flex; justify-content: space-between; }
.modal-btns button { width: 45%; font-size: 14px; }
.modal-btns .btn-confirm { background: #1890ff; color: #fff; }
.log-scroll-box { flex: 1; background: #f9f9f9; padding: 10px; border-radius: 6px; margin-bottom: 15px; transition: all 0.3s;}
.log-text { font-size: 12px; font-weight: 500; color: #111; line-height: 1.6; white-space: pre-wrap; transition: all 0.3s;}
.full-width { width: 100%; }

/* ================= 临时密码特制样式 ================= */
.safe-mode-section { background: #f6ffed; border: 1px solid #b7eb8f; }
.disabled-section { opacity: 0.5; pointer-events: none; filter: grayscale(100%); transition: all 0.3s;}
.add-pwd-form { display: flex; justify-content: space-between; align-items: center; margin-bottom: 15px; background: #f9f9f9; padding: 10px; border-radius: 8px;}
.days-input-wrap { display: flex; align-items: center; }
.days-label { font-size: 13px; color: #666;}
.days-input { width: 40px; text-align: center; font-size: 16px; font-weight: bold; color: #1890ff; background: #fff; border: 1px solid #ddd; border-radius: 4px; margin: 0 8px;}
.btn-generate-pwd { font-size: 13px; line-height: 2.6; padding: 0 15px; background: #1890ff; color: #fff; border-radius: 6px; margin: 0;}
.temp-pwd-row { display: flex; align-items: center; justify-content: space-between; background: #fff; padding: 12px; border-radius: 8px; margin-bottom: 10px; border: 1px solid #eee; transition: all 0.3s;}
.pwd-info { display: flex; flex-direction: column; justify-content: center;}
.pwd-number { font-size: 22px; font-weight: bold; color: #2f54eb; letter-spacing: 2px; line-height: 1; margin-bottom: 6px; display: block;}
.pwd-status { font-size: 12px; display: block; line-height: 1.2;}

.pwd-status.active { color: #52c41a; }
.pwd-status.pending { color: #faad14; }
.btn-del-pwd { background: #fff1f0; color: #ff4d4f; font-size: 12px; padding: 0 12px; line-height: 2.2; border-radius: 4px; border: none; margin: 0; }

/* 🚀 新增：报警遮罩层样式 (与首页完全一致) */
@keyframes shake { 0% { transform: translateX(0); } 25% { transform: translateX(-5px); } 50% { transform: translateX(5px); } 75% { transform: translateX(-5px); } 100% { transform: translateX(0); } }
.alarm-overlay { position: fixed; top: 0; left: 0; right: 0; bottom: 0; background: rgba(0, 0, 0, 0.75); z-index: 9999; display: flex; justify-content: center; align-items: center; }
.alarm-box { background: #fff; width: 80%; padding: 35px 25px; border-radius: 16px; text-align: center; box-shadow: 0 10px 30px rgba(255, 77, 79, 0.4); border-top: 6px solid #ff4d4f;}
.alarm-icon { font-size: 65px; display: block; margin-bottom: 10px; animation: heartbeat 1s infinite; }
.alarm-title { font-size: 24px; font-weight: bold; color: #ff4d4f; display: block; margin-bottom: 15px; }
.alarm-desc { font-size: 15px; color: #333; line-height: 1.6; display: block; margin-bottom: 15px; font-weight: bold;}
.alarm-time-badge { background: #fff1f0; color: #ff4d4f; border: 1px dashed #ffa39e; padding: 6px 15px; border-radius: 20px; font-size: 14px; font-weight: bold; margin-bottom: 25px; display: inline-block; }
.alarm-btn { background: #ff4d4f; color: #fff; font-weight: bold; border-radius: 25px; line-height: 2.8; font-size: 16px;}
@keyframes heartbeat { 0% { transform: scale(1); } 50% { transform: scale(1.15); } 100% { transform: scale(1); } }

/* ================= 🚀 新增：SD卡日志弹窗专用的头部布局 ================= */
.modal-header-row { display: flex; justify-content: space-between; align-items: center; margin-bottom: 15px; padding-bottom: 10px; border-bottom: 1px solid #eee; }
.modal-title-left { font-size: 17px; font-weight: bold; color: #333; }
.btn-close-mini { background: #ff4d4f; color: #fff; font-size: 13px; height: 30px; line-height: 30px; padding: 0 15px; border-radius: 15px; margin: 0; border: none; }

/* ================= 🚀 新增：WiFi密码输入框可视切换样式 ================= */
.pwd-input-wrap { position: relative; width: 100%; margin-bottom: 10px; }
.pwd-input-wrap .no-margin { margin-bottom: 0 !important; padding-right: 42px !important; }
.eye-icon { position: absolute; right: 8px; top: 50%; transform: translateY(-50%); width: 22px; height: 22px; padding: 5px; z-index: 5; }

/* ================= SD卡日志图例样式 ================= */
.log-legend { margin-top: 25px; padding-bottom: 10px; }
.legend-divider { border-top: 4px double #d9d9d9; margin-bottom: 18px; } 
.legend-title { font-size: 14px; font-weight: bold; color: #555; margin-bottom: 15px; display: block; text-align: center; letter-spacing: 1px;}
.legend-subtitle { font-size: 13px; font-weight: bold; color: #666; display: block; margin-bottom: 6px; }
.legend-item { font-size: 12px; color: #888; display: block; line-height: 1.8; padding-left: 15px; }
.mt-10 { margin-top: 15px; }

/* ================== 深色模式全局样式覆盖 ================== */
.container.dark-mode { background-color: #222222; }
.dark-mode .section, .dark-mode .offline-box, .dark-mode .modal-content, .dark-mode .add-pwd-form, .dark-mode .temp-pwd-row, .dark-mode .config-box .input-box, .dark-mode .modal-input, .dark-mode .config-box .btn-outline { background-color: #333333; border-color: #444; color: #fdfdfd; }
.dark-mode .section-title, .dark-mode .fp-name, .dark-mode .modal-title, .dark-mode .step-text, .dark-mode .days-label, .dark-mode .offline-text, .dark-mode .config-box .sub-header { color: #fdfdfd; }
.dark-mode .fp-id, .dark-mode .section-desc, .dark-mode .offline-subtext { color: #aaa; }
.dark-mode .list-item, .dark-mode .section-header-row { border-color: #444; }
.dark-mode .log-scroll-box, .dark-mode .step-guide { background-color: #2a2a2a; border-color: #444;}
.dark-mode .log-text { color: #ffffff; font-weight: 500; }
.dark-mode .safe-mode-section { background-color: #223a22; border-color: #3a753a; }
.dark-mode .warning-section { background-color: #3a2222; border-color: #753a3a; }
.dark-mode .ap-config-section { background-color: #223040; border-color: #3a5575; }
.dark-mode .fp-name.highlight { color: #ff4d4f; } 
.dark-mode .pwd-status.active { color: #73d13d; } 
.dark-mode .pwd-status.pending { color: #ffc53d; } 
.dark-mode .sync-wrap { color: #40a9ff; } 
.dark-mode .avatar-circle { background-color: #444; color: #69b1ff; } 
.dark-mode .pwd-number { color: #85a5ff; } 
.dark-mode .alarm-box { background-color: #333333; border-top-color: #cf1322; }
.dark-mode .alarm-title, .dark-mode .alarm-desc { color: #fdfdfd; }
.dark-mode .alarm-time-badge { background: #444; color: #ff4d4f; border-color: #cf1322;}

/* 🚀 深色模式下的图例与头部适配 */
.dark-mode .modal-header-row { border-color: #444; }
.dark-mode .modal-title-left { color: #fdfdfd; }
.dark-mode .legend-divider { border-top-color: #555; }
.dark-mode .legend-title { color: #ccc; }
.dark-mode .legend-subtitle { color: #aaa; }
.dark-mode .legend-item { color: #777; }
</style>