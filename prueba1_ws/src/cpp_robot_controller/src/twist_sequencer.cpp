#include <chrono>
#include <memory>
#include <cmath>
#include <algorithm> // para std::clamp
#include "rclcpp/rclcpp.hpp"
#include "geometry_msgs/msg/twist.hpp"
#include "nav_msgs/msg/odometry.hpp"

using namespace std::chrono_literals;

class OdomTurnSequencer : public rclcpp::Node
{
public:
  OdomTurnSequencer()
  : Node("odom_turn_sequencer"), state_(0), current_theta_(0.0), target_theta_(0.0), prev_error_(0.0), initialized_(false)
  {
    // --- DECLARACIÓN DE PARÁMETROS DINÁMICOS ---
    this->declare_parameter("kp", 1.0);
    this->declare_parameter("min_speed", 0.35);
    this->declare_parameter("max_speed", 1.5);
    this->declare_parameter("tolerance", 0.1); // radianes (~5.7 grados)

    publisher_ = this->create_publisher<geometry_msgs::msg::Twist>("/cmd_vel", 10);
    
    sub_odom_ = this->create_subscription<nav_msgs::msg::Odometry>(
      "/odom", 10, std::bind(&OdomTurnSequencer::odom_callback, this, std::placeholders::_1));

    timer_ = this->create_wall_timer(
      20ms, std::bind(&OdomTurnSequencer::control_loop, this));
      
    RCLCPP_INFO(this->get_logger(), "Secuenciador Parametrizado Iniciado...");
  }

private:
  double normalize_angle(double angle) {
    while (angle > M_PI) angle -= 2.0 * M_PI;
    while (angle < -M_PI) angle += 2.0 * M_PI;
    return angle;
  }

  void odom_callback(const nav_msgs::msg::Odometry::SharedPtr msg)
  {
    double siny_cosp = 2 * (msg->pose.pose.orientation.w * msg->pose.pose.orientation.z);
    double cosy_cosp = 1 - 2 * (msg->pose.pose.orientation.z * msg->pose.pose.orientation.z);
    current_theta_ = std::atan2(siny_cosp, cosy_cosp);

    if (!initialized_) {
      target_theta_ = normalize_angle(current_theta_ + M_PI / 2.0); 
      prev_error_ = normalize_angle(target_theta_ - current_theta_);
      initialized_ = true;
    }
  }

  void control_loop()
  {
    if (!initialized_) return;

    // Obtener parámetros en tiempo real
    double kp = this->get_parameter("kp").as_double();
    double min_speed = this->get_parameter("min_speed").as_double();
    double max_speed = this->get_parameter("max_speed").as_double();
    double tolerance = this->get_parameter("tolerance").as_double();

    auto msg = geometry_msgs::msg::Twist();
    double error = normalize_angle(target_theta_ - current_theta_);

    if (state_ == 0) { // ESTADO: GIRANDO
      
      bool inside_window = std::abs(error) < tolerance; 
      bool crossed_zero = (std::abs(error - prev_error_) < M_PI) && 
                          ((prev_error_ > 0 && error < 0) || (prev_error_ < 0 && error > 0));

      if (inside_window || crossed_zero) {
        msg.angular.z = 0.0;
        state_ = 1;
        stop_time_ = this->now();
        RCLCPP_INFO(this->get_logger(), "Objetivo alcanzado. Error final: %.3f rad.", error);
      } 
      else {
        double cmd_w = kp * error;
        cmd_w = std::clamp(cmd_w, -max_speed, max_speed);

        if (std::abs(cmd_w) < min_speed) {
            cmd_w = (error > 0) ? min_speed : -min_speed;
        }
        
        msg.angular.z = cmd_w;
      }
      prev_error_ = error;
      
    } else if (state_ == 1) { // ESTADO: ESPERA
      msg.angular.z = 0.0;
      if ((this->now() - stop_time_).seconds() >= 5.0) {
        // CORRECCIÓN: Sumar 90 grados al objetivo ANTERIOR, no a la posición actual
        target_theta_ = normalize_angle(target_theta_ + M_PI / 2.0);
        prev_error_ = normalize_angle(target_theta_ - current_theta_);
        state_ = 0;
        RCLCPP_INFO(this->get_logger(), "Iniciando siguiente giro...");
      }
    }
    publisher_->publish(msg);
  }

  int state_; 
  double current_theta_;
  double target_theta_;
  double prev_error_;
  bool initialized_;
  rclcpp::Time stop_time_;
  
  rclcpp::Subscription<nav_msgs::msg::Odometry>::SharedPtr sub_odom_;
  rclcpp::TimerBase::SharedPtr timer_;
  rclcpp::Publisher<geometry_msgs::msg::Twist>::SharedPtr publisher_;
};

int main(int argc, char * argv[])
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<OdomTurnSequencer>());
  rclcpp::shutdown();
  return 0;
}