using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Data;
using System.Diagnostics;
using System.Drawing;
using System.IO.Ports;
using System.Linq;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace SerialEx
{
    public partial class Form1 : Form
    {
        const int N_AREAS = 32;
        CheckBox[] parking_areas = new CheckBox[N_AREAS];

        byte next_id = 0;
        StringBuilder receiveBuffer = new StringBuilder();

        public Form1() //생성자
        {
            InitializeComponent();

            for (int i = 0; i <= 20; i++) {
                comboBoxPort.Items.Add($"COM{i}");
            }


            for (int i = 0; i < 32; i++)
            {
                Control[] found = this.Controls.Find("checkBox" + (i + 1), true);
                if (found.Length > 0)
                {
                    parking_areas[i] = found[0] as CheckBox;
                    parking_areas[i].Text = "구역" + (i + 1);
                }
            }

            labelTotal.Text = N_AREAS.ToString();
            UpdateLabels();

            timer.Interval = 50;
            timer.Start();
        }

        public void UpdateLabels() 
        {
            int count = 0;
            for (int i = 0; i < parking_areas.Length; i++) 
            {
                if (parking_areas[i].Checked)
                    count++;
            }
            labelPark.Text = count.ToString();
            labelRemain.Text = (N_AREAS-count).ToString();



        }

        private void buttonConnect_Click(object sender, EventArgs e)
        {


            if (buttonConnect.Text == "닫기") 
            {
                if (serialPort.IsOpen) 
                {
                    try
                    {
                        serialPort.Close();
                    }
                    catch (Exception ex) 
                    {
                    }
                }
                buttonConnect.Text = "연결";
                return;
            }



            string strPort = comboBoxPort.SelectedItem?.ToString();

            if (string.IsNullOrEmpty(strPort))
            {
                MessageBox.Show("포트를 선택해 주세요.");
                return;
            }

            try
            {
                if (!serialPort.IsOpen)
                {
                    //포트설정
                    serialPort.PortName = strPort;
                    serialPort.BaudRate = 9600;
                    serialPort.Parity = System.IO.Ports.Parity.None;
                    serialPort.DataBits = 8;
                    serialPort.StopBits = StopBits.One;

                    serialPort.Open();
                    Debug.WriteLine($"{strPort} 포트를 열었습니다.");
                    buttonConnect.Text = "닫기";
                }
                else
                {
                    MessageBox.Show("이미 포트가 열려 있습니다.");
                }
            }

            catch (Exception ex)
            {
                MessageBox.Show("포트 열기 실패: " + ex.Message);
            }





        }

        private void timer_Tick(object sender, EventArgs e)
        {
            if (!serialPort.IsOpen)
                return;


            string frame = "";

            lock (receiveBuffer)
            {
                if (receiveBuffer.Length > 0)
                {
                    frame = receiveBuffer.ToString();
                    receiveBuffer.Clear();
                }
            }
            bool ok = false;
            if (!string.IsNullOrEmpty(frame))
            { 
                ProtocolData rx = AsciiProtocol.MasterReceive(frame);
                if (rx != null)
                { 
                    ok = true;
                    if (rx.SlaveId < N_AREAS)
                    {
                        bool parked = (rx.Data == 1);
                        parking_areas[rx.SlaveId].Checked = parked;
                    }
                }
            }

            parking_areas[AsciiProtocol.g_last_slave_id].Enabled = ok;


            try
            {
                string cmd = AsciiProtocol.MasterRead(next_id, 0x10);
                serialPort.Write(cmd);
                if (++next_id >= N_AREAS)
                    next_id = 0;
            }
            catch (Exception ex) 
            {
            }

        }

        private void serialPort_DataReceived(object sender, System.IO.Ports.SerialDataReceivedEventArgs e)
        {
            try
            {
                string incoming = serialPort.ReadExisting();

                lock (receiveBuffer) // 스레드 안전하게
                {
                    receiveBuffer.Append(incoming);
                }
            }
            catch (Exception ex)
            { 
            }
        }

        private void Form1_FormClosed(object sender, FormClosedEventArgs e)
        {

            if (serialPort.IsOpen)
            { 
                serialPort.Close();
                Debug.WriteLine("포트를 닫았습니다. ");
            }

        }
    }

}
