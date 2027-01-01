# 可选预置应用宝

仅提供构建规则和校验清单。自行从[腾讯官方详情页](https://sj.qq.com/appdetail/com.tencent.android.qqdownloader)取得有权使用的 Android 标准包。已验证的版本为 9.3.2（9322130），包名为 com.tencent.android.qqdownloader，大小为 52,185,793 字节。渠道包即使版本号相同，也可能具有不同的摘要。输入不匹配时脚本会停止。

先按[Android 编译说明](../../../../../docs/BUILD.md#开发-android)准备工作树。从仓库根目录运行下列命令。APK 和 JNI 文件只保存在个人 Android 工作树，不要提交到 Git。

~~~bash
module="$ANDROID/device/alldocube/T811M/prebuilt/TencentAppStore"
python3 -IB "$module/verify.py" --prepare /path/to/TencentAppStore.apk
bash scripts/android.sh "$ANDROID" build TencentAppStore
python3 -IB "$module/verify.py" --built
~~~

导入使用 Android 工作树的 JDK 21、apksigner、aapt 和 zipalign，检查原文件 SHA-256、包名、版本和腾讯签名证书，核对 37 个 ARM64 库。再次核验已导入的输入时省略 --prepare 和 APK 路径。脚本拒绝覆盖已有输入。

设备配置在存在 APK 时将模块选入 product。安装路径为 /product/app/TencentAppStore，未授予特权、未指定为唯一市场。保留原始签名，另行安装 APK 中压缩的 ARM64 库。缺少 APK 时仍可构建不带该应用的产品。发布时应使用新构建的 product 镜像。仅重签旧版镜像不会加入应用。
