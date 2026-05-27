import sys
if sys.prefix == '/usr':
    sys.real_prefix = sys.prefix
    sys.prefix = sys.exec_prefix = '/home/oswi/C-ROS/C-ROS-FutBot/visual_servoing_ws/install/simple_controller'
