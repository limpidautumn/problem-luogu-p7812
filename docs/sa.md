# 模拟退火
Simulated Annealing

设 $s$ 为物理系统的热力学状态，$E(s)$ 为当前状态下的系统内能 (需要最小化的函数)。设 $T$ 为温度：初始较大，经过一定时间后结束为 $T=0$。

每次迭代中，取邻态 $s_\text{new}$。从 $s$ 转移到 $s_\text{new}$ 的概率为 $P(e,\ e_\text{new},\ T)$，取决于两状态的能量 $e=E(s),\ e_\text{new}=E(s_\text{new})$ 及温度 $T$。

在 Kirkpatrick et al. 的方法中：

$$
P(e,e_\text{new},T)=\begin{cases}
1,& e_\text{new} < e, \\
\exp(-(e_\text{new}-e)/T),& \text{otherwise}.
\end{cases}
$$
