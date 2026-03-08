'use strict';
const db = uniCloud.database();

exports.main = async (event, context) => {
	let body = event.body;
	if (event.isBase64Encoded) { body = Buffer.from(body, 'base64').toString('utf8'); }
	if (typeof body === 'string') { try { body = JSON.parse(body); } catch(e){} }

	const rawMsg = body.msg;
	const topic = body.topic;

	if (!rawMsg || rawMsg === 'on') return { code: 0, msg: '忽略无效或心跳消息' };

	try {
		const lockData = typeof rawMsg === 'string' ? JSON.parse(rawMsg) : rawMsg;

		// === 【1. 处理新指纹录入】 ===
		if (lockData.type === 'new_fp') {
            // 🚀 【核心修改】：删除了往 lock_logs 写记录的代码，现在只往 lock_users 写！
			const existUser = await db.collection('lock_users').where({ fp_id: lockData.id, device_topic: topic }).get();
			if (existUser.data.length === 0) {
				await db.collection('lock_users').add({
					fp_id: lockData.id,
					alias: "", 
					create_date: Date.now(),
					device_topic: topic || 'unknown'
				});
			}
			return { code: 0, msg: '新指纹已记录占位，不生成历史日志' };
		}
		
		// === 【2. 处理直接删除指纹 (最新需求)】 ===
		if (lockData.type === 'del_fp') {
			// 核心：只删 lock_users 库，绝对不往 lock_logs 里写删除日志！
			if (lockData.id !== undefined && lockData.id !== null) {
				await db.collection('lock_users').where({
					fp_id: lockData.id,
					device_topic: topic
				}).remove();
			}
			return { code: 0, msg: '云端指纹档案已无痕抹除' };
		}
		
		// === 【3. 处理普通的开锁和告警日志】 ===
		if (lockData.type === 'unlock' || lockData.type === 'alarm') {
			await db.collection('lock_logs').add({
				type: lockData.type,
				method: lockData.method || '未知',
				unlock_id: lockData.id || 0,
				action: lockData.msg || '操作成功',
				device_time: lockData.time || new Date().toISOString(),
				device_topic: topic || 'unknown',
				create_time: Date.now() 
			});
			return { code: 0, msg: '存库成功' };
		} 
		
		return { code: 0, msg: '非日志类型，忽略' };
		
	} catch(e) {
		console.error("处理失败:", e);
		return { code: -1, msg: '处理失败', error: e.message };
	}
};