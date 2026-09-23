module earfquake (
    input clk,           
    input sensor_do,     
    input reset_btn,      
    output reg relay_bulb,
    output reg relay_buzzer,
    output reg led_red,
    output reg led_green,
    output reg [6:0] seg, 
    output reg dig_1,     
    output reg dig_2      
);  
    reg sync_sensor;
    reg [27:0] debounce_counter; 
    reg alarm_triggered = 0;

    always @(posedge clk) begin
        sync_sensor <= sensor_do; 

        if (sync_sensor == 1'b1) begin
            if (debounce_counter < 150000000) begin 
                debounce_counter <= debounce_counter + 1;
            end else begin
                alarm_triggered <= 1'b1; 
            end
        end else if (reset_btn == 1'b1) begin
            alarm_triggered <= 1'b0; 
            debounce_counter <= 0;
        end else begin
            if (debounce_counter > 0) begin
                debounce_counter <= debounce_counter - 1; 
            end
        end
    end

    
    reg [24:0] stagger_counter = 0;
    reg bulb_enable = 0;

    always @(posedge clk) begin
        if (alarm_triggered) begin
            
            if (stagger_counter < 25000000) begin
                stagger_counter <= stagger_counter + 1;
                bulb_enable <= 1'b0;
            end else begin
                bulb_enable <= 1'b1;
            end
        end else begin
            
            stagger_counter <= 0;
            bulb_enable <= 0;
        end
    end

    
    always @(*) begin
        if (alarm_triggered) begin
            led_red      = 1'b1; 
            led_green    = 1'b0; 
            
            
            relay_buzzer = 1'b0; 

            
            if (bulb_enable) begin
                relay_bulb = 1'b0; 
            end else begin
                relay_bulb = 1'b1; 
            end

        end else begin
            relay_bulb   = 1'b1; 
            relay_buzzer = 1'b1; 
            led_red      = 1'b0; 
            led_green    = 1'b1; 
        end
    end

    
    reg [15:0] mux_counter; 
    reg current_digit;      

    always @(posedge clk) begin
        mux_counter <= mux_counter + 1;
        if (mux_counter == 16'd50000) begin 
            current_digit <= ~current_digit; 
            mux_counter <= 0;
        end
    end

    always @(*) begin
        if (alarm_triggered) begin
            seg = 7'b1111001; // 'E' 
        end else begin
            seg = 7'b0111111; // '0' 
        end

        if (current_digit == 0) begin
            dig_1 = 1'b0; 
            dig_2 = 1'b1; 
        end else begin
            dig_1 = 1'b1; 
            dig_2 = 1'b0; 
        end
    end

endmodule