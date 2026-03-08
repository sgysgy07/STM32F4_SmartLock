<template>
	<view class="container" :class="{'dark-mode': isDarkMode}">
		<view class="header">
			<text class="title">开锁历史记录</text>
			<text class="subtitle">云端完整数据记录</text>
		</view>

		<scroll-view scroll-y class="list-box" @scrolltolower="loadMore">
			<view class="list-item" v-for="(item, index) in logList" :key="item._id || index">
				<view class="icon-wrap">
					<text class="icon">{{ getDisplayIcon(item) }}</text>
				</view>
				
				<view class="content-wrap">
					<view class="top-row">
						<text class="method">{{ getDisplayText(item) }}</text>
						<text class="time">{{ formatTime(item.device_time || item.create_time) }}</text>
					</view>
					<text class="action" :class="{'success': item.action && item.action.includes('成功')}">{{ item.action }}</text>
				</view>
			</view>
			
			<view class="load-more-status" v-if="logList.length > 0">
				<button class="btn-load-more" @click="loadMore" :disabled="isLoading || noMoreData">
					{{ isLoading ? '正在加载...' : (noMoreData ? '已到底部，无更多记录' : '点击加载更早记录') }}
				</button>
			</view>
			
			<view v-if="isInitialLoading" class="empty-state">
				<text class="state-icon pulse">⏳</text>
				<text>正在拉取云端记录...</text>
			</view>
			
			<view v-else-if="logList.length === 0" class="empty-state">
				<text class="state-icon">📭</text>
				<text>暂无历史记录</text>
			</view>
		</scroll-view>
	</view>
</template>

<script setup>
import { ref, onMounted } from 'vue';
import { onShow } from '@dcloudio/uni-app';

const db = uniCloud.database();
const logList = ref([]);
const userMap = ref({}); 

const isInitialLoading = ref(true); // 🚀 新增：首屏专属加载状态
const isLoading = ref(false);       // 用于底部的分页加载状态
const noMoreData = ref(false);
const pageSize = 15;
const isDarkMode = ref(uni.getStorageSync('themeMode') === 'dark');

onShow(() => {
	isDarkMode.value = (uni.getStorageSync('themeMode') === 'dark'); 
});

const fetchUsers = async () => {
	try {
		const res = await db.collection('lock_users').get();
		const tempMap = {};
		res.result.data.forEach(u => { tempMap[u.fp_id] = u.alias; });
		userMap.value = tempMap;
	} catch(e) {}
};

const fetchLogs = async () => {
	if (isLoading.value || noMoreData.value) return;
	isLoading.value = true;
	
	try {
		const res = await db.collection('lock_logs')
			.orderBy('create_time', 'desc')
			.skip(logList.value.length)
			.limit(pageSize)
			.get();
			
		if (res.result.data.length < pageSize) { noMoreData.value = true; }
		logList.value = [...logList.value, ...res.result.data];
	} catch(e) {
		uni.showToast({ title: '记录获取失败', icon: 'none' });
	} finally {
		isLoading.value = false;
	}
};

const loadMore = () => { fetchLogs(); };

const getDisplayText = (item) => {
	if (item.type === 'alarm') return '安全警报';
	if (item.type === 'new_fp') return '录入指纹';
	if (item.type === 'status') return '状态同步';
	
	// 🚀 核心修改：指纹和双重认证统一显示格式为 [ID:x(备注名)]
	if (item.method === 'fp') {
		const uid = item.unlock_id !== undefined ? item.unlock_id : item.id;
		if (uid === 0 || String(uid) === '0' || uid === undefined || uid === null) { 
			return `指纹 [ID:0(管理员)]`; 
		}
		const alias = userMap.value[uid];
		return alias ? `指纹 [ID:${uid}(${alias})]` : `指纹 [ID:${uid}]`;
	}
	if (item.method === 'pAf') {
		const uid = item.unlock_id !== undefined ? item.unlock_id : item.id;
		if (uid === 0 || String(uid) === '0' || uid === undefined || uid === null) { 
			return `双重认证 [ID:0(管理员)]`; 
		}
		const alias = userMap.value[uid];
		return alias ? `双重认证 [ID:${uid}(${alias})]` : `双重认证 [ID:${uid}]`;
	}
	
	if (item.method === 'pwd') return '固定密码';
	if (item.method === 'tmp') return '临时访客密码';
	if (item.method === 'app') return '远程开锁';
	if (item.method === 'card') return '刷卡开锁'; 
	
	return '未知方式';
};

const getDisplayIcon = (item) => {
	if (item.type === 'alarm') return '🚨';
	if (item.type === 'new_fp') return '➕';
	if (item.type === 'status') return '🔄';
	
	if (item.method === 'fp') return '👆';
	if (item.method === 'pAf') return '🛡️';
	if (item.method === 'pwd') return '🔢';
	if (item.method === 'tmp') return '🎫';
	if (item.method === 'app') return '📱';
	if (item.method === 'card') return '💳'; 
	return '🔓';
};

const formatTime = (ts) => {
	if(!ts) return '';
	const d = new Date(ts);
	const month = (d.getMonth() + 1).toString().padStart(2, '0');
	const date = d.getDate().toString().padStart(2, '0');
	const hour = d.getHours().toString().padStart(2, '0');
	const min = d.getMinutes().toString().padStart(2, '0');
	const sec = d.getSeconds().toString().padStart(2, '0');
	return `${month}-${date} ${hour}:${min}:${sec}`;
};

onMounted(async () => {
	isInitialLoading.value = true;
	
	// 🚀 优化：使用 Promise.all 让两个网络请求同时跑，时间直接减半！
	await Promise.all([
		fetchUsers(),
		fetchLogs()
	]);
	
	isInitialLoading.value = false;
});
</script>

<style>
.container { min-height: 100vh; background-color: #f5f7fa; padding: 20px; box-sizing: border-box; transition: background-color 0.3s;}
.header { margin-bottom: 20px; padding-top: 10px; }
.title { font-size: 24px; font-weight: bold; color: #333; display: block; transition: color 0.3s;}
.subtitle { font-size: 14px; color: #999; margin-top: 5px; display: block; }
.list-box { height: calc(100vh - 100px); }
.list-item { background: #fff; border-radius: 12px; padding: 15px; margin-bottom: 15px; display: flex; align-items: center; box-shadow: 0 4px 12px rgba(0,0,0,0.03); transition: all 0.3s;}
.icon-wrap { width: 40px; height: 40px; border-radius: 50%; background: #e6f7ff; display: flex; justify-content: center; align-items: center; margin-right: 15px; flex-shrink: 0; transition: all 0.3s;}
.icon { font-size: 20px; }
.content-wrap { flex: 1; }
.top-row { display: flex; justify-content: space-between; align-items: center; margin-bottom: 5px; }
.method { font-size: 16px; font-weight: bold; color: #333; transition: color 0.3s;}
.time { font-size: 12px; color: #999; }
.action { font-size: 14px; color: #666; transition: color 0.3s;}
.action.success { color: #52c41a; }
.load-more-status { text-align: center; padding: 15px 0; }
.btn-load-more { font-size: 14px; color: #1890ff; background: transparent; border: none; }
.btn-load-more::after { border: none; }
.btn-load-more[disabled] { color: #ccc; }

/* 🚀 优化：空状态与加载状态的排版 */
.empty-state { display: flex; flex-direction: column; align-items: center; justify-content: center; padding: 60px 0; color: #999; font-size: 14px; }
.state-icon { font-size: 40px; margin-bottom: 15px; opacity: 0.8; }
@keyframes pulse { 0% { opacity: 0.5; } 50% { opacity: 1; } 100% { opacity: 0.5; } }
.pulse { animation: pulse 1.5s infinite; }

/* ================== 深色模式样式 ================== */
.container.dark-mode { background-color: #222222; }
.dark-mode .title { color: #fdfdfd; }
.dark-mode .subtitle { color: #aaa; }
.dark-mode .list-item { background-color: #333333; box-shadow: 0 4px 12px rgba(0,0,0,0.2); }
.dark-mode .method { color: #fdfdfd; }
.dark-mode .action { color: #ccc; }
.dark-mode .icon-wrap { background-color: #444; }
.dark-mode .empty-state { color: #888; }

/* 保护彩色字，不被全局白色覆盖 */
.dark-mode .action.success { color: #73d13d; } 
.dark-mode .btn-load-more { color: #40a9ff; }  
</style>